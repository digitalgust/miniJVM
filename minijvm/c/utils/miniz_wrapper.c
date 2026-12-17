#include "miniz.h"
#include "miniz_wrapper.h"
#include "spinlock.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* Keep the file handle scoped to one operation. Even a read-only FILE can
 * prevent reopening a Windows archive for update through a different link. */
static spinlock_t zip_gate = {0};

void zip_file_lock(void) { spin_lock_adaptive(&zip_gate); }
void zip_file_unlock(void) { spin_unlock(&zip_gate); }

static int zip_reader_open(mz_zip_archive *archive, const char *path) {
    zip_file_lock();
    if (mz_zip_reader_init_file(archive, path, MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY)) {
        return 1;
    }
    zip_file_unlock();
    return 0;
}

static void zip_reader_close(mz_zip_archive *archive) {
    mz_zip_reader_end(archive);
    zip_file_unlock();
}

static s32 zip_find_file(mz_zip_archive *zipArchive, const char *filename,
                         mz_zip_archive_file_stat *file_stat) {
    int file_index;
    if (filename && filename[0] == '/') filename++;
    file_index = mz_zip_reader_locate_file(zipArchive, filename, NULL,
                                           MZ_ZIP_FLAG_CASE_SENSITIVE);
    if (file_index < 0 || !mz_zip_reader_file_stat(zipArchive, file_index, file_stat)) {
        return -1;
    }
    return file_index;
}

static s32 zip_loadfile_from_archive(mz_zip_archive *zipArchive,
                                    char const *filename, ByteBuf *buf) {
    s32 file_index;
    mz_zip_archive_file_stat file_stat = {0};

    /* ZIP/JAR entry names are case-sensitive, including Java class names. */
    file_index = zip_find_file(zipArchive, filename, &file_stat);
    if (file_index < 0 || file_stat.m_uncomp_size > INT_MAX) {
        return -1;
    }
    {
        size_t uncompressed_size = (size_t) file_stat.m_uncomp_size;
        bytebuf_expand(buf, (s32) uncompressed_size);
        /* The exact case-sensitive lookup above already found the index. */
        if (mz_zip_reader_extract_to_mem(zipArchive, (mz_uint) file_index,
                                         buf->buf, uncompressed_size,
                                         MZ_ZIP_FLAG_CASE_SENSITIVE) == MZ_FALSE) {
            return -1;
        }
        buf->wp = (s32) uncompressed_size;
    }
    return 0;
}

s32 zip_loadfile(char const *jarpath, char const *filename, ByteBuf *buf) {
    mz_zip_archive zipArchive = {0};
    s32 ret;
    if (!zip_reader_open(&zipArchive, jarpath)) {
        return -1;
    }
    ret = zip_loadfile_from_archive(&zipArchive, filename, buf);
    zip_reader_close(&zipArchive);
    return ret;
}

s32 zip_loadfile_to_mem(char const *jarpath, char const *filename, c8 *buf, s64 bufsize) {
    mz_zip_archive archive = {0};
    s32 file_index;
    s32 ret = -1;
    mz_zip_archive_file_stat file_stat = {0};
    if (bufsize < 0 || (u64) bufsize > SIZE_MAX) return -1;
    if (!zip_reader_open(&archive, jarpath)) return -1;
    file_index = zip_find_file(&archive, filename, &file_stat);
    if (file_index >= 0 && file_stat.m_uncomp_size == (mz_uint64) bufsize &&
        mz_zip_reader_extract_to_mem(&archive, (mz_uint) file_index,
                                     buf, (size_t) bufsize,
                                     MZ_ZIP_FLAG_CASE_SENSITIVE) != MZ_FALSE) {
        ret = 0;
    }
    zip_reader_close(&archive);
    return ret;
}

s64 zip_get_file_unzip_size(char const *jarpath, char const *filename) {
    mz_zip_archive archive = {0};
    s32 file_index;
    s64 ret = -1;
    mz_zip_archive_file_stat file_stat = {0};

    if (!zip_reader_open(&archive, jarpath)) return -1;
    file_index = zip_find_file(&archive, filename, &file_stat);
    if (file_index >= 0 && file_stat.m_uncomp_size <= LLONG_MAX) {
        ret = (s64) file_stat.m_uncomp_size;
    }
    zip_reader_close(&archive);
    return ret;
}

s32 zip_get_file_index(char const *jarpath, char const *filename) {
    mz_zip_archive archive = {0};
    s32 file_index;
    s32 ret = -1;
    mz_zip_archive_file_stat file_stat = {0};

    if (!zip_reader_open(&archive, jarpath)) return -1;
    file_index = zip_find_file(&archive, filename, &file_stat);
    if (file_index >= 0) {
        ret = file_index;
    }
    zip_reader_close(&archive);
    return ret;
}


s32 zip_savefile_mem(char const *jarpath, char const *filename, char const *buf, int size) {
    mz_zip_archive zipArchive = {0};
    int ret = 0;
    if (filename && filename[0] == '/') filename++;

    zip_file_lock();
    if (!mz_zip_reader_init_file(&zipArchive, jarpath, MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY)) {
        if (!mz_zip_writer_init_file(&zipArchive, jarpath, 0)) ret = -1;
    } else if (!mz_zip_writer_init_from_reader(&zipArchive, jarpath)) {
        /* Some conversion failures already close the reader. */
        if (zipArchive.m_pState) mz_zip_reader_end(&zipArchive);
        ret = -1;
    }
    if (ret == 0) {
        if (!mz_zip_writer_add_mem(&zipArchive, filename, buf, size, MZ_DEFAULT_COMPRESSION)) ret = -1;
        if (!mz_zip_writer_finalize_archive(&zipArchive)) ret = -1;
        if (!mz_zip_writer_end(&zipArchive)) ret = -1;
    }
    zip_file_unlock();
    return ret;
}


s32 zip_savefile(char const *jarpath, char const *filename, ByteBuf *buf) {
    return zip_savefile_mem(jarpath, filename, buf->buf, buf->wp);
}

s32 zip_filecount(char *jarpath) {
    int file_index = 0;
    mz_zip_archive zipArchive = {0};
    mz_zip_archive_file_stat file_stat = {0};

    int ret = 0;
    if (!zip_reader_open(&zipArchive, jarpath)) {//
        ret = -1;
    } else {
        ret = mz_zip_reader_get_num_files(&zipArchive);
        zip_reader_close(&zipArchive);
    }
    return ret;
}

ArrayList *zip_get_filenames(char *jarpath) {
    mz_zip_archive zipArchive = {0};

    ArrayList *list = arraylist_create(0);
    int ret = 0;
    if (!zip_reader_open(&zipArchive, jarpath)) {//
        ret = -1;
    } else {
        int count = mz_zip_reader_get_num_files(&zipArchive);
        int i;
        for (i = 0; i < count; i++) {
            char buf[1024];
            mz_uint requiremore = mz_zip_reader_get_filename(&zipArchive, i, buf, 1024);
            if (strlen(buf)) {
                Utf8String *ustr = utf8_create_c(buf);
                arraylist_push_back_unsafe(list, ustr);
            }
        }

        zip_reader_close(&zipArchive);
    }
    return list;
}

void zip_destroy_filenames_list(ArrayList *list) {
    s32 i;
    for (i = 0; i < list->length; i++) {
        Utf8String *ustr = arraylist_get_value_unsafe(list, i);
        if (ustr) {
            utf8_destroy(ustr);
        }
    }
    arraylist_destroy(list);
}

s32 zip_is_directory(char *jarpath, int index) {
    mz_zip_archive zipArchive = {0};

    int ret = -1;
    if (!zip_reader_open(&zipArchive, jarpath)) {//
        ret = -1;
    } else {

        ret = mz_zip_reader_is_file_a_directory(&zipArchive, index);
        zip_reader_close(&zipArchive);
    }
    return ret;
}

s32 zip_extract(char *zip_data, int size, ByteBuf *data) {
    mz_zip_archive zipArchive = {0};
    mz_zip_archive_file_stat file_stat = {0};
    int ret = 0;
    if (mz_zip_reader_init_mem(&zipArchive, zip_data, size, MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY) == MZ_FALSE) {//
        ret = -1;
    } else {
        if (!mz_zip_reader_file_stat(&zipArchive, 0, &file_stat)) {
            ret = -1;
        } else {
            size_t uncompressed_size = (size_t) file_stat.m_uncomp_size;
            bytebuf_expand(data, (s32) uncompressed_size);
            mz_bool p = mz_zip_reader_extract_to_mem(&zipArchive, 0, data->buf, uncompressed_size, 0);
            if (p == MZ_FALSE) {
                ret = -1;
            } else {
                data->wp = uncompressed_size;
            }
        }
        mz_zip_reader_end(&zipArchive);
    }
    return ret;
}

s32 zlib_extract(char *zlib_data, int size, int expected_size, ByteBuf *data) {
    mz_ulong out_len;
    int ret;

    if (zlib_data == NULL || data == NULL || size < 0 || expected_size < 0) {
        return -1;
    }
    if (expected_size == 0) {
        data->wp = 0;
        return 0;
    }

    bytebuf_expand(data, expected_size);
    out_len = (mz_ulong) expected_size;
    ret = mz_uncompress((unsigned char *) data->buf, &out_len, (const unsigned char *) zlib_data, (mz_ulong) size);
    if (ret != MZ_OK || out_len != (mz_ulong) expected_size) {
        data->wp = 0;
        return -1;
    }
    data->wp = (s32) out_len;
    return 0;
}

s32 zlib_compress(char *data, int size, ByteBuf *zlib_data) {
    mz_ulong max_len;
    mz_ulong out_len;
    unsigned char *compressed_data;
    int ret;

    if (data == NULL || zlib_data == NULL || size < 0) {
        return -1;
    }
    if (size == 0) {
        zlib_data->wp = 0;
        return 0;
    }

    max_len = mz_compressBound((mz_ulong) size);
    compressed_data = (unsigned char *) MZ_MALLOC(max_len);
    if (compressed_data == NULL) {
        return -1;
    }

    out_len = max_len;
    ret = mz_compress(compressed_data, &out_len, (const unsigned char *) data, (mz_ulong) size);
    if (ret != MZ_OK) {
        MZ_FREE(compressed_data);
        return -1;
    }

    bytebuf_write_batch(zlib_data, (char *) compressed_data, (s32) out_len);
    MZ_FREE(compressed_data);
    return 0;
}

s32 zip_compress(char *data, int size, ByteBuf *zip_data) {
    mz_zip_archive zipArchive = {0};
    int ret = 0;
    if (mz_zip_writer_init_heap(&zipArchive, 0, 0) == MZ_FALSE) {//
        ret = -1;
    } else {
        if (mz_zip_writer_add_mem(&zipArchive, "", data, size, MZ_DEFAULT_COMPRESSION) == MZ_FALSE) {//
            ret = -1;
        } else {
            void *buf = NULL;
            size_t outSize = 0;
            if (mz_zip_writer_finalize_heap_archive(&zipArchive, &buf, &outSize) == MZ_FALSE) {//
                ret = -1;
            } else {
                bytebuf_write_batch(zip_data, buf, (s32) outSize);
            }
        }
        mz_zip_writer_end(&zipArchive);
    }
    return ret;
}

// 修改gzip_compress函数，生成完整的GZIP格式
s32 gzip_compress(char *data, int size, ByteBuf *gzip_data) {
    mz_stream stream = {0};
    int status;
    mz_ulong crc = mz_crc32(MZ_CRC32_INIT, (const unsigned char *) data, size);

    // 分配压缩缓冲区 - 预留头部(10字节)和尾部(8字节)的空间
    mz_ulong compressed_size = mz_compressBound(size) + 18;
    unsigned char *compressed_data = (unsigned char *) MZ_MALLOC(compressed_size);
    if (!compressed_data) {
        return -1;
    }

    // 写入GZIP头部
    compressed_data[0] = 0x1F;  // ID1
    compressed_data[1] = 0x8B;  // ID2
    compressed_data[2] = 0x08;  // CM = DEFLATE
    compressed_data[3] = 0x00;  // FLG
    compressed_data[4] = 0x00;  // MTIME (4 bytes)
    compressed_data[5] = 0x00;
    compressed_data[6] = 0x00;
    compressed_data[7] = 0x00;
    compressed_data[8] = 0x00;  // XFL
    compressed_data[9] = 0xFF;  // OS = unknown

    // 设置压缩流
    stream.next_in = (const unsigned char *) data;
    stream.avail_in = size;
    stream.next_out = compressed_data + 10;  // 跳过GZIP头
    stream.avail_out = compressed_size - 18;  // 减去头和尾的大小

    // 初始化deflate
    status = mz_deflateInit2(&stream, MZ_DEFAULT_LEVEL, MZ_DEFLATED, -MZ_DEFAULT_WINDOW_BITS, 8, MZ_DEFAULT_STRATEGY);
    if (status != MZ_OK) {
        MZ_FREE(compressed_data);
        return -1;
    }

    // 执行压缩
    status = mz_deflate(&stream, MZ_FINISH);
    if (status != MZ_STREAM_END) {
        mz_deflateEnd(&stream);
        MZ_FREE(compressed_data);
        return -1;
    }

    // 获取压缩后的大小
    mz_ulong compressed_len = stream.total_out;
    mz_deflateEnd(&stream);

    // 写入CRC32和原始大小(8字节尾部)
    unsigned char *footer = compressed_data + 10 + compressed_len;
    *(mz_uint32 *) footer = crc;
    *(mz_uint32 *) (footer + 4) = size;

    // 写入到输出缓冲区
    bytebuf_write_batch(gzip_data, (char *) compressed_data, compressed_len + 18);
    MZ_FREE(compressed_data);

    return 0;
}

// 修改gzip_extract函数，解析标准GZIP格式
s32 gzip_extract(char *gzip_data, int size, ByteBuf *data) {
    if (size < 18 ||
        (unsigned char) gzip_data[0] != 0x1F ||
        (unsigned char) gzip_data[1] != 0x8B ||
        (unsigned char) gzip_data[2] != 0x08) {
        return -1;  // 无效的GZIP格式
    }

    mz_stream stream = {0};
    int status;

    // 读取原始大小(从尾部)
    mz_uint32 original_size = *(mz_uint32 *) (gzip_data + size - 4);
    mz_uint32 expected_crc = *(mz_uint32 *) (gzip_data + size - 8);

    // 分配解压缓冲区
    unsigned char *uncompressed_data = (unsigned char *) MZ_MALLOC(original_size);
    if (!uncompressed_data) {
        return -1;
    }

    // 设置解压流
    stream.next_in = (unsigned char *) gzip_data + 10;  // 跳过GZIP头
    stream.avail_in = size - 18;  // 减去头和尾的大小
    stream.next_out = uncompressed_data;
    stream.avail_out = original_size;

    // 初始化inflate
    status = mz_inflateInit2(&stream, -MZ_DEFAULT_WINDOW_BITS);
    if (status != MZ_OK) {
        MZ_FREE(uncompressed_data);
        return -1;
    }

    // 执行解压
    status = mz_inflate(&stream, MZ_FINISH);
    mz_inflateEnd(&stream);

    if (status != MZ_STREAM_END || stream.total_out != original_size) {
        MZ_FREE(uncompressed_data);
        return -1;
    }

    // 验证CRC32
    mz_uint32 computed_crc = mz_crc32(MZ_CRC32_INIT, uncompressed_data, original_size);
    if (computed_crc != expected_crc) {
        MZ_FREE(uncompressed_data);
        return -1;
    }

    // 写入到输出缓冲区
    bytebuf_write_batch(data, (char *) uncompressed_data, original_size);
    MZ_FREE(uncompressed_data);

    return 0;
}

//
//
//void test_gzip_compression() {
//    // 测试数据
//    const char *original_data = "这是一个测试字符串，用于验证gzip压缩和解压功能是否正常工作。";
//    int original_size = strlen(original_data) + 1; // 包含null终止符
//
//    // 初始化缓冲区
//    ByteBuf *compressed_buf = bytebuf_create(1024);
//    ByteBuf *decompressed_buf = bytebuf_create(1024);
//
//    // 压缩数据
//    printf("开始压缩...\n");
//    int compress_result = gzip_compress((char *) original_data, original_size, compressed_buf);
//    if (compress_result != 0) {
//        printf("压缩失败!\n");
//        return;
//    }
//    printf("压缩成功，压缩后大小: %d 字节\n", compressed_buf->wp);
//
//    // 解压数据
//    printf("开始解压...\n");
//    int decompress_result = gzip_extract(compressed_buf->buf, compressed_buf->wp, decompressed_buf);
//    if (decompress_result != 0) {
//        printf("解压失败!\n");
//        return;
//    }
//    printf("解压成功，解压后大小: %d 字节\n", decompressed_buf->wp);
//
//    // 比较数据
//    if (original_size != decompressed_buf->wp) {
//        printf("数据大小不一致! 原始: %d, 解压后: %d\n", original_size, decompressed_buf->wp);
//    } else if (memcmp(original_data, decompressed_buf->buf, original_size) != 0) {
//        printf("数据内容不一致!\n");
//    } else {
//        printf("测试通过! 原始数据和解压数据完全一致。\n");
//    }
//
//    // 清理
//    bytebuf_destroy(compressed_buf);
//    bytebuf_destroy(decompressed_buf);
//}
//
//void test_gzip_file_compression() {
//    const char *input_file = "./f"; // 输入文件路径
//    const char *compressed_file = "./test_compressed.gz"; // 压缩后文件路径
//    const char *decompressed_file = "./test_decompressed.dat"; // 解压后文件路径
//
//    // 1. 读取原始文件内容
//    ByteBuf *original_buf = bytebuf_create(0);
//    FILE *fp = fopen(input_file, "rb");
//    if (!fp) {
//        printf("无法打开输入文件: %s\n", input_file);
//        return;
//    }
//
//    fseek(fp, 0, SEEK_END);
//    long file_size = ftell(fp);
//    fseek(fp, 0, SEEK_SET);
//
//    bytebuf_expand(original_buf, file_size);
//    fread(original_buf->buf, 1, file_size, fp);
//    original_buf->wp = file_size;
//    fclose(fp);
//
//    // 2. 压缩数据
//    ByteBuf *compressed_buf = bytebuf_create(0);
//    printf("开始压缩文件...\n");
//    if (gzip_compress(original_buf->buf, original_buf->wp, compressed_buf) != 0) {
//        printf("文件压缩失败\n");
//        goto cleanup;
//    }
//    printf("压缩成功，压缩后大小: %d 字节\n", compressed_buf->wp);
//
//
//    // 保存压缩文件
//    fp = fopen(compressed_file, "wb");
//    if (!fp) {
//        printf("无法创建压缩文件\n");
//        goto cleanup;
//    }
//    fwrite(compressed_buf->buf, 1, compressed_buf->wp, fp);
//    fclose(fp);
//
//
//
//    compressed_file = "./f_c.gz";
//    FILE *fp1 = fopen(compressed_file, "rb");
//    if (!fp1) {
//        printf("无法打开输入文件: %s\n", compressed_file);
//        return;
//    }
//
//    fseek(fp1, 0, SEEK_END);
//    long file_size1 = ftell(fp1);
//    fseek(fp1, 0, SEEK_SET);
//
//    bytebuf_expand(compressed_buf, file_size1);
//    fread(compressed_buf->buf, 1, file_size, fp1);
//    compressed_buf->wp = file_size1;
//    fclose(fp1);
//    // 3. 解压数据
//    ByteBuf *decompressed_buf = bytebuf_create(0);
//    printf("开始解压文件...\n");
//    if (gzip_extract(compressed_buf->buf, compressed_buf->wp, decompressed_buf) != 0) {
//        printf("文件解压失败\n");
//        goto cleanup;
//    }
//    printf("解压成功，解压后大小: %d 字节\n", decompressed_buf->wp);
//
//    // 保存解压文件
//    fp = fopen(decompressed_file, "wb");
//    if (!fp) {
//        printf("无法创建解压文件\n");
//        goto cleanup;
//    }
//    fwrite(decompressed_buf->buf, 1, decompressed_buf->wp, fp);
//    fclose(fp);
//
//    // 4. 验证数据一致性
//    if (original_buf->wp != decompressed_buf->wp) {
//        printf("警告: 文件大小不一致 (原始: %d, 解压后: %d)\n", original_buf->wp, decompressed_buf->wp);
//    } else if (memcmp(original_buf->buf, decompressed_buf->buf, original_buf->wp) != 0) {
//        printf("警告: 文件内容不一致\n");
//    } else {
//        printf("测试成功! 原始文件和解压文件完全一致\n");
//    }
//
//    cleanup:
//    // 释放资源
//    if (original_buf) bytebuf_destroy(original_buf);
//    if (compressed_buf) bytebuf_destroy(compressed_buf);
//    if (decompressed_buf) bytebuf_destroy(decompressed_buf);
//}
//
//
//int main() {
//    test_gzip_compression();
//    test_gzip_file_compression();
//    return 0;
//}
