#include <unity.h>
#include <string.h>
#include <stdint.h>

// CsvWriter and its dependency (types.h) use only standard C headers —
// safe to compile and test on the native host without Arduino.
// Include the implementation directly: PlatformIO native tests do not
// automatically link files from src/, so we pull in the .cpp explicitly.
#include "../../src/utils/csv_writer.cpp"

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static GPSRecord makeRecord() {
    GPSRecord r{};
    r.timestamp   = 1746573600UL;
    r.latitude    = 51.507400;
    r.longitude   = -0.127800;
    r.altitude_m  = 32.1f;
    r.speed_kmh   = 12.4f;
    r.heading_deg = 274.0f;
    r.hdop        = 0.9f;
    r.satellites  = 9;
    r.battery_pct = 87;
    r.valid       = true;
    return r;
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

void test_buildRow_returns_nonzero_length() {
    GPSRecord rec = makeRecord();
    char buf[256];
    size_t len = CsvWriter::buildRow(rec, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(0, len);
}

void test_buildRow_ends_with_crlf() {
    GPSRecord rec = makeRecord();
    char buf[256];
    size_t len = CsvWriter::buildRow(rec, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(1, len);
    TEST_ASSERT_EQUAL('\r', buf[len - 2]);
    TEST_ASSERT_EQUAL('\n', buf[len - 1]);
}

void test_buildRow_contains_timestamp() {
    GPSRecord rec = makeRecord();
    char buf[256];
    CsvWriter::buildRow(rec, buf, sizeof(buf));
    TEST_ASSERT_NOT_NULL(strstr(buf, "1746573600"));
}

void test_buildRow_contains_latitude() {
    GPSRecord rec = makeRecord();
    char buf[256];
    CsvWriter::buildRow(rec, buf, sizeof(buf));
    // Latitude should appear with 6 decimal places
    TEST_ASSERT_NOT_NULL(strstr(buf, "51.507400"));
}

void test_buildRow_contains_battery() {
    GPSRecord rec = makeRecord();
    char buf[256];
    CsvWriter::buildRow(rec, buf, sizeof(buf));
    TEST_ASSERT_NOT_NULL(strstr(buf, "87"));
}

void test_buildRow_returns_zero_on_tiny_buffer() {
    GPSRecord rec = makeRecord();
    char buf[8];  // too small
    size_t len = CsvWriter::buildRow(rec, buf, sizeof(buf));
    TEST_ASSERT_EQUAL(0, len);
}

void test_buildRow_nine_comma_separated_fields() {
    GPSRecord rec = makeRecord();
    char buf[256];
    size_t len = CsvWriter::buildRow(rec, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN(0, len);

    // Count commas — 9 fields means 8 commas
    int commas = 0;
    for (size_t i = 0; i < len; i++) {
        if (buf[i] == ',') commas++;
    }
    TEST_ASSERT_EQUAL(8, commas);
}

// ---------------------------------------------------------------------------

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_buildRow_returns_nonzero_length);
    RUN_TEST(test_buildRow_ends_with_crlf);
    RUN_TEST(test_buildRow_contains_timestamp);
    RUN_TEST(test_buildRow_contains_latitude);
    RUN_TEST(test_buildRow_contains_battery);
    RUN_TEST(test_buildRow_returns_zero_on_tiny_buffer);
    RUN_TEST(test_buildRow_nine_comma_separated_fields);
    return UNITY_END();
}
