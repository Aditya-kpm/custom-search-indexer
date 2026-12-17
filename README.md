# Custom Search Indexer

An offline semantic desktop search engine. Indexes local files once and searches by meaning using a transformer model running locally on CPU via ONNX Runtime.

![Semantic Search UI](assets/screenshot.png)

## Overview

Substring tools such as Windows Search and `grep` require exact keyword matches. This tool embeds text chunks into 384-dimensional vectors using a sentence transformer, quantizes them to `int8`, and executes brute-force cosine similarity at query time with AVX2 SIMD intrinsics. All indexing and inference run locally without network access.

## Architecture

```text
search_ui.pyw (Python/Tkinter GUI)
  | spawns
main.exe (CLI: index | search)
  |-- indexer.cpp : crawl folders, extract text, chunk (350w, 50w overlap),
  |                 embed via ONNX, quantize to int8, write binary index
  |-- search.cpp  : embed query via ONNX, mmap index_chunks.bin,
                    dequantize int8->float32 (AVX2), 8-acc FMA dot product,
                    top-10 min-heap
  | uses
model/model.onnx (all-MiniLM-L6-v2, 384-dim) + model/vocab.txt
```

## Design Notes

| Component | Implementation |
|---|---|
| `int8` quantized vectors | 4x smaller index than `float32`; a 10K-chunk index is ~7 MB. |
| Memory-mapped I/O | `CreateFileMapping` / `MapViewOfFile` for zero-copy reads. |
| AVX2 dot product | 8 independent FMA accumulator chains; searches 10K chunks in under 100 ms. |
| Cache-line aligned records | `ChunkRecord` is padded to 704 bytes with compile-time `static_assert` alignment checks. |
| Overlapping chunks | 350-word chunks with 50-word overlap across boundaries. |

## Binary Index Format

```c
IndexHeader    (64 bytes)  // magic, version, counts
FileRecord[]               // file_id, path, mtime, size
ChunkRecord[]              // int8[384] vector, file_id, byte_offset, snippet
```

Defined in [`index_format.h`](index_format.h) with compile-time size assertions.

## Requirements

- Windows 10/11
- ONNX Runtime (`onnxruntime.dll`, CPU provider)
- Sentence transformer model in `model/model.onnx` + `model/vocab.txt` (e.g., `all-MiniLM-L6-v2`)
- Python 3.8+ with `tkinter` (for the GUI)
- MSVC with AVX2 support (to build from source)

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
3. Enter a query and press Enter to rank results by semantic similarity.
4. Click any result path to open the file.

### CLI

```powershell
main.exe index --out indices/my_project C:\path\to\folder
main.exe search "how does the memory allocator work" --indices indices/my_project
```

## License

MIT License. See `LICENSE`.
