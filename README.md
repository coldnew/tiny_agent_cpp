# TinyAgent C++ Clone

`tiny_agent_cpp` is a C++ rewrite of the Python [tiny_agent](https://github.com/wp931120/tiny_agent.git) project with the same core feature set:

- SSE streaming chat output
- iterative tool-calling loop
- short-term + long-term memory persistence
- markdown skill loading system
- OpenAI-compatible chat completion backend
- same frontend contract and API routes

## Features

### 1) Streaming chat (`/api/chat`)
- Uses Server-Sent Events (SSE)
- Emits event types compatible with the original frontend:
  - `text_delta`
  - `tool_call_start`
  - `tool_call_end`
  - `token_usage`
  - `error`

### 2) Tool calling loop
- Supports model tool calls across multiple iterations
- Includes loop fuse: max 10 iterations per turn
- Re-injects tool result messages back into model context

### 3) Built-in tools
- `read_file`
- `write_file`
- `edit_file`
- `exec` (shell execution with deny-list safety guard)

### 4) Memory
- Conversation history persisted to:
  - `workspace/memory/default_history.json`
- Token counters persisted to:
  - `workspace/memory/default_tokens.json`
- Long-term memory markdown:
  - `workspace/memory/MEMORY.md`

### 5) Skills system
- Scans `workspace/skills/**/SKILL.md`
- Supports YAML frontmatter fields:
  - `description`
  - `active`
  - `always_load`

### 6) Frontend compatibility
- Serves static UI at:
  - `static/index.html`
- API behavior is aligned with the original Python app contract

## Project structure

```text
tiny_agent_cpp/
├── CMakeLists.txt
├── config.yaml
├── include/
│   ├── memory_store.hpp
│   ├── skills_loader.hpp
│   ├── context_builder.hpp
│   ├── tools.hpp
│   ├── openai_stream_client.hpp
│   ├── agent_loop.hpp
│   └── tiny_agent.hpp
├── src/
│   ├── main.cpp
│   ├── memory_store.cpp
│   ├── skills_loader.cpp
│   ├── context_builder.cpp
│   ├── tools.cpp
│   ├── openai_stream_client.cpp
│   ├── agent_loop.cpp
│   └── tiny_agent.cpp
├── static/
│   └── index.html
├── workspace/
│   ├── memory/
│   ├── outputs/
│   └── skills/
└── third_party/
    └── README.md
```

## API routes

- `POST /api/chat` - streaming chat (SSE)
- `GET /api/status` - list skills + tools
- `GET /api/memory` - long-term memory status
- `GET /api/history` - full message + token history
- `GET /api/outputs` - output file list
- `POST /api/upload` - upload file to outputs
- `POST /api/clear` - clear conversation/token memory
- `DELETE /api/outputs/{filename}` - delete output file

## Requirements

System dependencies:
- `cmake` (3.20+)
- C++17 compiler (`g++`/`clang++`)
- `libcurl`
- `yaml-cpp`
- `nlohmann-json` headers

HTTP server dependency:
- `cpp-httplib` (header-only)

## Build

```bash
cd tiny_agent_cpp
cmake -S . -B build
cmake --build build -j8
```

## Run

```bash
./build/tiny_agent_cpp
```

Server:
- `http://localhost:8000`

## Configuration

Edit `config.yaml`:

```yaml
llm:
  api_key: "your-api-key"
  model: "gpt-4o-mini"
  base_url: "https://api.openai.com/v1"
```

Alternative:
- set environment variable `OPENAI_API_KEY`

## Offline build note (important)

This environment may not allow GitHub access.  
`CMakeLists.txt` supports two modes:

1. Offline mode (recommended here):
   - place `httplib.h` at `third_party/httplib.h`
2. Online mode:
   - CMake auto-fetches `cpp-httplib` from GitHub via `FetchContent`

If build fails with fetch/network errors, use offline mode.
