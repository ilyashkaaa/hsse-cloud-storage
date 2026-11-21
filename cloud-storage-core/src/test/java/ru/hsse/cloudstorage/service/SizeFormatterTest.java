package ru.hsse.cloudstorage.service;

import org.junit.jupiter.api.Test;

import static org.junit.jupiter.api.Assertions.assertEquals;

class SizeFormatterTest {

    private static final long GB = 1024L * 1024 * 1024;

    @Test
    void formatsWholeGigabytes() {
        assertEquals("15.0 GB", SizeFormatter.toGigabytes(15 * GB));
    }

    @Test
    void formatsFractionWithDot() {
        assertEquals("1.5 GB", SizeFormatter.toGigabytes(GB + GB / 2));
    }

    @Test
    void formatsZero() {
        assertEquals("0.0 GB", SizeFormatter.toGigabytes(0));
    }
}
