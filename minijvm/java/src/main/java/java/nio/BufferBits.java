/* SPDX-License-Identifier: MIT */

package java.nio;

// The caller checks the entire range before access. Byte views may be unaligned.
final class BufferBits {
    private BufferBits() {}

    static short getShort(byte[] a, int i, boolean big) {
        return (short) (big ? (a[i] << 8) | (a[i + 1] & 255)
                            : (a[i + 1] << 8) | (a[i] & 255));
    }

    static void putShort(byte[] a, int i, short v, boolean big) {
        a[i] = (byte) (big ? v >>> 8 : v);
        a[i + 1] = (byte) (big ? v : v >>> 8);
    }

    static char getChar(byte[] a, int i, boolean big) {
        return (char) getShort(a, i, big);
    }

    static void putChar(byte[] a, int i, char v, boolean big) {
        putShort(a, i, (short) v, big);
    }

    static int getInt(byte[] a, int i, boolean big) {
        if (big) return (a[i] << 24) | ((a[i + 1] & 255) << 16)
                | ((a[i + 2] & 255) << 8) | (a[i + 3] & 255);
        return (a[i + 3] << 24) | ((a[i + 2] & 255) << 16)
                | ((a[i + 1] & 255) << 8) | (a[i] & 255);
    }

    static void putInt(byte[] a, int i, int v, boolean big) {
        if (big) {
            a[i] = (byte) (v >>> 24);
            a[i + 1] = (byte) (v >>> 16);
            a[i + 2] = (byte) (v >>> 8);
            a[i + 3] = (byte) v;
        } else {
            a[i] = (byte) v;
            a[i + 1] = (byte) (v >>> 8);
            a[i + 2] = (byte) (v >>> 16);
            a[i + 3] = (byte) (v >>> 24);
        }
    }

    static long getLong(byte[] a, int i, boolean big) {
        int hi = getInt(a, big ? i : i + 4, big);
        int lo = getInt(a, big ? i + 4 : i, big);
        return ((long) hi << 32) | (lo & 0xffffffffL);
    }

    static void putLong(byte[] a, int i, long v, boolean big) {
        putInt(a, big ? i : i + 4, (int) (v >>> 32), big);
        putInt(a, big ? i + 4 : i, (int) v, big);
    }

    static float getFloat(byte[] a, int i, boolean big) {
        return Float.intBitsToFloat(getInt(a, i, big));
    }

    static void putFloat(byte[] a, int i, float v, boolean big) {
        putInt(a, i, Float.floatToRawIntBits(v), big);
    }

    static double getDouble(byte[] a, int i, boolean big) {
        return Double.longBitsToDouble(getLong(a, i, big));
    }

    static void putDouble(byte[] a, int i, double v, boolean big) {
        putLong(a, i, Double.doubleToRawLongBits(v), big);
    }

    // Copy first for memmove semantics even when overlapping views differ in order.
    static void copy(byte[] src, int from, byte[] dst, int to, int count, int width, boolean swap) {
        int length = count * width;
        System.arraycopy(src, from, dst, to, length);
        if (swap) {
            for (int i = to; i < to + length; i += width) {
                for (int l = i, r = i + width - 1; l < r; l++, r--) {
                    byte t = dst[l];
                    dst[l] = dst[r];
                    dst[r] = t;
                }
            }
        }
    }
}
