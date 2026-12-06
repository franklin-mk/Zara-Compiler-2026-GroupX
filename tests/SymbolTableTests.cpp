#include <string>

#include <gtest/gtest.h>

#include "SymbolTable.hpp"

TEST(SymbolTableTest, AddsAndRetrievesUniqueEntries) {
  SymbolTable table;
  const size_t idxA = table.add("alpha");
  const size_t idxB = table.add("beta");
  const size_t idxC = table.add("gamma");

  EXPECT_EQ(idxA, 0u);
  EXPECT_EQ(idxB, 1u);
  EXPECT_EQ(idxC, 2u);
  EXPECT_EQ(table[idxA], "alpha");
  EXPECT_EQ(table[idxB], "beta");
  EXPECT_EQ(table[idxC], "gamma");
}

TEST(SymbolTableTest, DeduplicatesIdenticalEntriesAndPreservesIndices) {
  SymbolTable table;
  const size_t first = table.add("count");
  const size_t second = table.add("total");
  const size_t duplicateFirst = table.add("count");
  const size_t duplicateSecond = table.add("total");

  EXPECT_EQ(first, 0u);
  EXPECT_EQ(second, 1u);
  EXPECT_EQ(duplicateFirst, first);
  EXPECT_EQ(duplicateSecond, second);
  EXPECT_EQ(table[first], "count");
  EXPECT_EQ(table[second], "total");
}

TEST(SymbolTableTest, ChecksExistenceBeforeAndAfterAdd) {
  SymbolTable table;
  EXPECT_FALSE(table.exists("alpha"));
  EXPECT_FALSE(table.exists(""));

  [[maybe_unused]] const size_t idx = table.add("alpha");
  EXPECT_TRUE(table.exists("alpha"));
  EXPECT_FALSE(table.exists("Alpha"));
  EXPECT_FALSE(table.exists("alph"));
  EXPECT_FALSE(table.exists("alpha2"));
}

TEST(SymbolTableTest, UpdatesExistingEntryAndPreservesIndex) {
  SymbolTable table;
  const size_t idx0 = table.add("alpha");
  const size_t idx1 = table.add("beta");

  EXPECT_TRUE(table.update("alpha", "delta"));
  EXPECT_EQ(table[idx0], "delta");
  EXPECT_EQ(table[idx1], "beta");
  EXPECT_FALSE(table.exists("alpha"));
  EXPECT_TRUE(table.exists("delta"));

  // Adding the old name again should allocate a new slot rather than reusing idx0.
  const size_t idx2 = table.add("alpha");
  EXPECT_EQ(idx2, 2u);
  EXPECT_EQ(table[idx2], "alpha");
}

TEST(SymbolTableTest, ReturnsFalseWhenUpdatingMissingEntry) {
  SymbolTable table;
  [[maybe_unused]] const size_t idx = table.add("alpha");

  EXPECT_FALSE(table.update("missing", "other"));
  EXPECT_EQ(table[idx], "alpha");
  EXPECT_FALSE(table.exists("other"));
}

TEST(SymbolTableTest, HandlesEmptyStringsAndSpecialCharacters) {
  SymbolTable table;
  const size_t emptyIdx = table.add("");
  const size_t escapedIdx = table.add("line1\nline2\t\"quoted\"\\");

  EXPECT_EQ(emptyIdx, 0u);
  EXPECT_EQ(escapedIdx, 1u);
  EXPECT_TRUE(table.exists(""));
  EXPECT_TRUE(table.exists("line1\nline2\t\"quoted\"\\"));
  EXPECT_EQ(table[emptyIdx], "");
  EXPECT_EQ(table[escapedIdx], "line1\nline2\t\"quoted\"\\");
  EXPECT_EQ(table.add(""), emptyIdx);
}

TEST(SymbolTableTest, SupportsManyEntriesWithoutLosingOrder) {
  SymbolTable table;
  constexpr size_t count = 100;
  for (size_t i = 0; i < count; ++i) {
    const size_t idx = table.add("sym_" + std::to_string(i));
    EXPECT_EQ(idx, i);
  }

  for (size_t i = 0; i < count; ++i) {
    const std::string key = "sym_" + std::to_string(i);
    EXPECT_TRUE(table.exists(key));
    EXPECT_EQ(table.add(key), i);
    EXPECT_EQ(table[i], key);
  }
}
