#include <gtest/gtest.h>

#include <string>

#include "aerodata/sha256.hpp"

TEST(Sha256, MatchesKnownVectors) {
    EXPECT_EQ(aerodata::sha256_hex(""),
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(aerodata::sha256_hex("abc"),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    EXPECT_EQ(aerodata::sha256_hex("The quick brown fox jumps over the lazy dog"),
              "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592");
}

TEST(Sha256, HandlesMultiBlockInput) {
    const std::string message(1000, 'a');
    // echo -n $(python3 -c "print('a'*1000, end='')") | sha256sum
    EXPECT_EQ(aerodata::sha256_hex(message),
              "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");
}
