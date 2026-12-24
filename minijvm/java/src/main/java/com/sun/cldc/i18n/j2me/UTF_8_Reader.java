/* SPDX-License-Identifier: MIT */
package com.sun.cldc.i18n.j2me;

import com.sun.cldc.i18n.StreamReader;
import java.io.IOException;

/** Strict UTF-8 decoder. Malformed input is replaced with U+FFFD. */
public final class UTF_8_Reader extends StreamReader {
    private int pendingByte = -1;
    private int pendingLowSurrogate = -1;

    public int read() throws IOException {
        if (pendingLowSurrogate >= 0) {
            int low = pendingLowSurrogate;
            pendingLowSurrogate = -1;
            return low;
        }
        int codePoint = readCodePoint();
        if (codePoint <= 0xffff) {
            return codePoint; // Includes EOF (-1).
        }
        int value = codePoint - 0x10000;
        pendingLowSurrogate = 0xdc00 | (value & 0x3ff);
        return 0xd800 | (value >>> 10);
    }

    public int read(char[] output, int offset, int length) throws IOException {
        if (output == null) {
            throw new NullPointerException();
        }
        if (offset < 0 || length < 0 || offset > output.length - length) {
            throw new IndexOutOfBoundsException();
        }
        if (length == 0) {
            return 0;
        }
        int count = 0;
        if (pendingLowSurrogate >= 0) {
            output[offset + count++] = (char) pendingLowSurrogate;
            pendingLowSurrogate = -1;
        }
        while (count < length) {
            int codePoint = readCodePoint();
            if (codePoint < 0) {
                return count == 0 ? -1 : count;
            }
            if (codePoint <= 0xffff) {
                output[offset + count++] = (char) codePoint;
            } else {
                int value = codePoint - 0x10000;
                output[offset + count++] = (char) (0xd800 | (value >>> 10));
                char low = (char) (0xdc00 | (value & 0x3ff));
                if (count < length) {
                    output[offset + count++] = low;
                } else {
                    pendingLowSurrogate = low;
                }
            }
        }
        return count;
    }

    private int readCodePoint() throws IOException {
        int first = nextByte();
        if (first < 0) {
            return -1;
        }
        if (first < 0x80) {
            return first;
        }
        int needed;
        int value;
        int minimum;
        if (first >= 0xc2 && first <= 0xdf) {
            needed = 1;
            value = first & 0x1f;
            minimum = 0x80;
        } else if (first >= 0xe0 && first <= 0xef) {
            needed = 2;
            value = first & 0x0f;
            minimum = 0x800;
        } else if (first >= 0xf0 && first <= 0xf4) {
            needed = 3;
            value = first & 0x07;
            minimum = 0x10000;
        } else {
            return 0xfffd;
        }
        for (int i = 0; i < needed; i++) {
            int next = nextByte();
            if (next < 0) {
                return 0xfffd;
            }
            if ((next & 0xc0) != 0x80 || (i == 0 && ((first == 0xe0 && next < 0xa0)
                    || (first == 0xf0 && next < 0x90) || (first == 0xf4 && next > 0x8f)))) {
                pendingByte = next;
                return 0xfffd;
            }
            value = (value << 6) | (next & 0x3f);
        }
        if (value < minimum || value > 0x10ffff ||
                (value >= 0xd800 && value <= 0xdfff)) {
            return 0xfffd;
        }
        return value;
    }

    private int nextByte() throws IOException {
        if (pendingByte >= 0) {
            int value = pendingByte;
            pendingByte = -1;
            return value;
        }
        return in.read();
    }

    public int sizeOf(byte[] input, int offset, int length) {
        return decodeInto(input, offset, length, null);
    }

    // Decode a bounded byte slice, including any embedded U+0000. Keep the ASCII
    // case to one allocation and avoid retaining a large over-sized backing array.
    public static char[] decode(byte[] input, int offset, int length) {
        if (offset < 0 || length < 0 || offset > input.length - length)
            throw new IndexOutOfBoundsException();
        char[] result = new char[length];
        int used = decodeInto(input, offset, length, result);
        if (used == length) return result;
        char[] trimmed = new char[used];
        System.arraycopy(result, 0, trimmed, 0, used);
        return trimmed;
    }

    private static int decodeInto(byte[] input, int offset, int length, char[] output) {
        if (input == null) throw new NullPointerException();
        if (offset < 0 || length < 0 || offset > input.length - length)
            throw new IndexOutOfBoundsException();
        int count = 0;
        int end = offset + length;
        while (offset < end) {
            int first = input[offset++] & 255;
            if (first < 128) {
                if (output != null) output[count] = (char) first;
                count++;
                continue;
            }
            int needed = first < 0xc2 || first > 0xf4 ? -1 : first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
            int value = first & (needed == 1 ? 31 : needed == 2 ? 15 : 7);
            int consumed = 0;
            while (consumed < needed && offset < end) {
                int next = input[offset] & 255;
                if ((next & 0xc0) != 0x80) break;
                // Leave the offending byte for the next iteration.
                if (consumed == 0 && ((first == 0xe0 && next < 0xa0)
                        || (first == 0xf0 && next < 0x90) || (first == 0xf4 && next > 0x8f))) break;
                offset++;
                value = (value << 6) | (next & 63);
                consumed++;
            }
            if (consumed != needed || (value >= 0xd800 && value <= 0xdfff)) value = 0xfffd;
            if (value > 0xffff) {
                value -= 0x10000;
                if (output != null) output[count] = (char) (0xd800 | (value >>> 10));
                count++;
                value = 0xdc00 | (value & 1023);
            }
            if (output != null) output[count] = (char) value;
            count++;
        }
        return count;
    }

    public boolean markSupported() {
        return false;
    }
}
