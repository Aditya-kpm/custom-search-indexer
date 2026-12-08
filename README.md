# Custom Search Indexer

![C++](https://img.shields.io/badge/C++-17-00599C?style=flat-square&logo=cplusplus&logoColor=white)
![Python](https://img.shields.io/badge/Python-3.8+-3776AB?style=flat-square&logo=python&logoColor=white)
![Windows](https://img.shields.io/badge/Windows-0078D6?style=flat-square&logo=windows&logoColor=white)
![License: MIT](https://img.shields.io/badge/License-MIT-green.svg?style=flat-square)

An offline, **semantic** desktop search engine. Index local files once, then find content by *meaning* — not just keywords — using a transformer model running entirely on your CPU via ONNX Runtime.

![Antigravity Semantic Search UI](assets/screenshot.png)

## Why This Exists

Windows Search and `grep` match exact strings. If you search for "memory allocation" they won't find a file that talks about "arena-based buffer management." This tool embeds every text chunk into a 384-dimensional vector space using a sentence transformer, quantizes the vectors to `int8`, and performs brute-force cosine similarity at search time using AVX2 SIMD intrinsics.

Everything runs locally. No cloud, no API keys, no internet required.

## Architecture

```
┌────────────────────────────────────────────────────────────┐
│                      search_ui.pyw                         │
│               (Python/Tkinter dark-theme GUI)              │
│          Add folders → Index → Search → Click to open      │
└────────────────────────┬───────────────────────────────────┘
                         │ spawns
┌────────────────────────▼───────────────────────────────────┐
│                       main.exe                             │
│                  CLI: index | search                       │
├──────────────────┬─────────────────────────────────────────┤
│   indexer.cpp    │   search.cpp                            │
│                  │                                         │
│ • Crawl folders  │ • Embed query via ONNX                  │
│ • Extract text   │ • Memory-map index_chunks.bin           │
│   (.txt .md .py  │ • Dequantize int8→float32 (AVX2)       │
│    .c .cpp .pdf  │ • 8-accumulator FMA dot product         │
│    .docx ...)    │ • Top-10 results via min-heap           │
│ • Chunk (350w,   │                                         │
│   50w overlap)   │                                         │
│ • Embed via ONNX │                                         │
│ • Quantize to    │                                         │
│   int8 vectors   │                                         │
│ • Write binary   │                                         │
│   index files    │                                         │
└──────────────────┴─────────────────────────────────────────┘
                         │ uses
┌────────────────────────▼───────────────────────────────────┐
│                 model/model.onnx                           │
│       all-MiniLM-L6-v2 (384-dim sentence embeddings)      │
│           + model/vocab.txt (WordPiece tokenizer)          │
└────────────────────────────────────────────────────────────┘
```

## Key Design Decisions

| Decision | Rationale |
|---|---|
| **int8 quantized vectors** | 4× smaller index than float32. A 10K-chunk index fits in ~7MB. |
| **Memory-mapped I/O** | `CreateFileMapping` / `MapViewOfFile` — OS handles paging, zero-copy reads. |
| **AVX2 dot product** | 8 independent FMA accumulator chains saturate both Skylake FMA ports. Search over 10K chunks completes in <100ms. |
| **Cache-line aligned records** | `ChunkRecord` is padded to exactly 704 bytes. `static_assert` enforces 64-byte alignment at compile time. |
| **Overlapping chunks** | 350-word chunks with 50-word overlap prevent context loss at chunk boundaries. |

## Binary Index Format

```c
IndexHeader    (64 bytes)  — magic, version, counts
FileRecord[]                — file_id, path, mtime, size
ChunkRecord[]               — int8[384] vector, file_id, byte_offset, snippet
```

Defined in [`index_format.h`](index_format.h) with compile-time size assertions.

## Requirements

- **Windows 10/11**
- **ONNX Runtime** (`onnxruntime.dll` — CPU provider)
- **A sentence transformer model** in `model/model.onnx` + `model/vocab.txt` (e.g., `all-MiniLM-L6-v2`)
- **Python 3.8+** with `tkinter` (for the GUI)
- **MSVC** with AVX2 support (for building from source)

## Build

```bat
cl /O2 /arch:AVX2 /std:c++17 /I"path/to/onnxruntime/include" ^
   main.cpp /link onnxruntime.lib /OUT:main.exe
```

## Usage

### GUI
```powershell
pythonw search_ui.pyw
```
1. Click **Add Folder** to register directories.
2. Select a folder and click **Index Selected** to build the vector index.
3. Type a natural-language query and hit Enter. Results are ranked by semantic similarity.
4. Click any result path to open the file directly.

### CLI
```powershell
# Index a folder
main.exe index --out indices/my_project C:\path\to\folder

# Search
main.exe search "how does the memory allocator work" --indices indices/my_project
```

## License

MIT
