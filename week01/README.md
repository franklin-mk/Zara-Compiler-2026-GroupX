# Week 1: Overview of Compilers and Symbol Table

## Overview
This branch implements the **Week 1** milestone for the Zara Programming Language Compiler (CCS 3207), focusing on compiler fundamentals and a foundational **Symbol Table**.

## Objectives & Scope
- **Supported Data Types:** `Integer`, `Float`, `String`, `Array`, and `Stack`.
- **Core Symbol Table Operations:**
  - **Add:** Insert new variables and subprograms with their types and scopes.
  - **Update:** Modify attributes or values of existing entries.
  - **Search:** Check whether an identifier exists in the symbol table.
  - **Retrieve:** Fetch stored metadata (data type, category, scope) for a given identifier.
- **Zara Test Program:** Demonstrates variable declarations across all five data types alongside subprogram definitions and verifies symbol table accuracy.

## Build & Run (C++26 + CMake)