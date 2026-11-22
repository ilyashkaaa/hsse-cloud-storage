package ru.hsse.cloudstorage.service;

import java.util.Locale;

/** Переводит байты в строку вида "15.0 GB" - в таком формате размеры ждёт NotificationService. */
public final class SizeFormatter {

    private static final double BYTES_IN_GB = 1024.0 * 1024.0 * 1024.0;

    private SizeFormatter() {
    }

    public static String toGigabytes(long bytes) {
        // Locale.ROOT - чтобы разделителем всегда была точка, а не запятая.
        return String.format(Locale.ROOT, "%.1f GB", bytes / BYTES_IN_GB);
    }
}
