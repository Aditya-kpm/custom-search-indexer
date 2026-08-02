# Custom Desktop Search Indexer

A lightning-fast custom file indexing engine and search UI built specifically for Windows.

## Overview
This project provides an alternative to the standard Windows Search by implementing a custom C++ indexer utilizing IFilter APIs. It extracts text and metadata from files at high speeds and stores them in optimized binary chunks. 

The backend is paired with a sleek Python-based UI for instantly searching the indexed data.

## Features
- **High-Speed C++ Backend:** `ifilter_test.cpp`, `indexer.cpp`, and `search.cpp` handle the heavy lifting.
- **Custom Binary Format:** Uses optimized `.bin` files (`index_files.bin`, `index_chunks.bin`) for rapid O(1) lookups.
- **Python Search UI:** `search_ui.pyw` offers a lightweight, snappy graphical interface.
- **PowerShell Integration:** `SearchUI.ps1` allows quick launching from the shell.

## Build Instructions
1. Compile the C++ source files using MSVC or your preferred compiler to generate `ifilter_test.exe`.
2. Run the executable to build the initial index.
3. Launch `search_ui.pyw` to query the index.
