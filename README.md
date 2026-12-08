# HTTP-Proxy

HTTP through a chain of 1–5 proxy hops, with onion-style AES-256-GCM layers between them. C++17, OpenSSL.

`systems` · `C++17` `OpenSSL` `threads` · [![ci](https://github.com/bok1c4/HTTP-Proxy/actions/workflows/ci.yml/badge.svg)](https://github.com/bok1c4/HTTP-Proxy/actions/workflows/ci.yml) · [bok1c4.com](https://bok1c4.com/#work)

## What it is

HTTP-Proxy is a C++17 learning project that sends HTTP traffic through a chain of one to five proxy hops to a small HTTP server, with layered encryption between the hops in the style of Tor's onion routing. One program, `bin/main`, starts the HTTP server and every hop as threads of one process on one machine. The plan it follows is in [notes.md](notes.md): an HTTP server, then a single-hop proxy, then a multi-hop chain, then encryption between hops, onion routing, a SOCKS5 client and scaling work. The first three steps and the encryption between hops are built; the key exchange, SOCKS5 and the scaling steps are not.

## How it works

### Components

```mermaid
flowchart LR
  C(["client, e.g. curl"])
  subgraph P["bin/main (one process)"]
    MAIN["main.cpp: asks for 1 to 5 hops, draws ports, makes keys, starts threads"]
    H1["hop 1: entry (ProxyServer)"]
    H2["hop 2 (ProxyServer)"]
    HN["hop N: exit (ProxyServer)"]
    HS["HttpServer on :8080"]
  end
  FILES[("content/*.html")]

  C -- "plain HTTP" --> H1
  H1 -- "frames, N-1 layers" --> H2
  H2 -- "frames, fewer layers" --> HN
  HN -- "plain HTTP" --> HS
  HS --> FILES
  MAIN -. "keys and next-hop port" .-> H1
  MAIN -.-> H2
  MAIN -.-> HN
```

| File | What it does |
|---|---|
| `main.cpp` | Reads the number of hops (1–5) from standard input, draws one random port per hop, opens every listening socket, generates the keys, then starts one thread for the HTTP server and one per hop. Each hop points at the next hop's port; the last points at 8080. |
| `utils.cpp` | `generatePorts`: distinct random ports from 1024–65535, never 8080. |
| `http_sockets.cpp` | `HttpSocket`: opens the listening sockets. The HTTP server binds `0.0.0.0:8080`; each hop binds `127.0.0.1:<port>`. |
| `http_server.cpp` | `HttpServer`: accepts one connection at a time, reads the request with one `recv` of up to 4095 bytes and answers from `content/`: `/`, `/about` and `/contact` with 200, other paths with the 404 page, methods other than GET with 405. Closes the connection after each response. |
| `proxy/proxy.cpp` | `ProxyServer`: a hop. Accepts one connection at a time, connects to the next hop (or the HTTP server) and calls `relay`. |
| `proxy/relay.cpp` | `relay`: copies bytes both ways with `poll()` until both sides have closed, adding or removing the hop's encryption layers on the way. |
| `proxy/onion.cpp` | `onion`: AES-256-GCM `seal` and `open` (OpenSSL), the frame format and `layersForHop`, which says what each hop encrypts or decrypts. |

### What each hop does to the bytes

With one hop, the hop copies bytes unchanged. With N hops, the links between hops carry frames: a 4-byte big-endian length, then a 12-byte random nonce, the ciphertext and a 16-byte tag. Every hop after the first has two keys, one per direction.

| Hop | From the previous side | Toward the server | Toward the client |
|---|---|---|---|
| 1, the entry | plain bytes from the client | seals each read once per later hop, innermost for hop N | opens hop 2's layer, then the next, down to hop N's |
| 2 to N-1 | frames | opens its own layer | seals with its own key |
| N, the exit | frames | opens its own layer and writes plaintext to the HTTP server | seals with its own key |

A frame that does not open (wrong key or changed bytes), or one longer than 64 KiB, ends the connection.

### One request through three hops

```mermaid
sequenceDiagram
  participant C as Client
  participant E as Hop 1 (entry)
  participant M as Hop 2
  participant X as Hop 3 (exit)
  participant S as HttpServer :8080
  C->>E: GET /about (plain)
  E->>M: frame seal(k2, seal(k3, request))
  M->>X: frame seal(k3, request)
  X->>S: GET /about (plain)
  S->>S: choosePage, read content/about.html
  S-->>X: 200 OK and page, then close
  X-->>M: frame seal(k3 back, reply)
  M-->>E: frame seal(k2 back, seal(k3 back, reply))
  E-->>C: 200 OK and page (plain), then close
```

Each hop opens its connection to the next hop when a client connects to it, so one client connection makes one connection on every link. When the server closes, each hop passes the end of the stream back with `shutdown`, and closes both sockets when both directions are done.

## Design decisions

Points marked *(inferred)* are my reading of the code and are not stated in the repository.

- **Every hop is a thread of one process.** `main.cpp` builds the whole chain on `127.0.0.1`, so a chain needs one command and no configuration. *(Inferred: it keeps the learning steps small; `notes.md` puts running hops on several machines in its last phase.)*
- **Hops relay bytes; they do not parse HTTP.** A hop never reads the request: it connects to a fixed next address and copies bytes. The chain always ends at the built-in server, so this is not a forward proxy that can reach any web site (which needs the request's target, `CONNECT`, or SOCKS5, still on the roadmap).
- **Random ports per run.** Each hop gets a fresh port from 1024–65535, printed at start-up; the client connects to the first. Ports below 1024 would need root.
- **Sockets first, threads second.** Every listening socket is opened before any thread starts, so a port already in use ends the program with a message instead of an abort.
- **Layered encryption with AES-256-GCM.** Each layer both hides and authenticates its bytes, so a changed byte on a link is detected at the next hop. Every later hop has a key per direction, so a frame cannot be sent back the way it came. Nonces are random because the keys live as long as the process and a counter would repeat across connections.
- **Keys handed over in memory.** All hops share one process, so `main.cpp` gives the entry the later hops' keys directly. There is no key exchange over the network: this is the part of Phase 3 (`notes.md`: RSA for key exchange) that is not built.
- **One hop means no encryption.** There is no link between hops to protect; the client and server links are plain in every case.
- **`poll()` on blocking sockets.** A hop waits on both of its sockets at once, so neither direction waits for the other and replies of any size pass through.
- **Tests without a framework.** `tests/check.h` is a ten-line `CHECK` macro, so the tests build with the program's own compiler and flags.

## Running it

You need a C++17 compiler (the Makefile uses `clang++`), `make`, and OpenSSL's libcrypto with headers (`libssl-dev` on Debian and Ubuntu). The end-to-end test also needs `curl`.

```bash
make
```

Run it from the repository root, because the server reads `content/` from the working directory:

```bash
./bin/main
```

It asks for the number of hops, then prints the ports, first hop first. For example:

```
Enter number of proxy hopping you want (1-5):
3
You entered: 3
41873 22519 50322
```

Send a request to the first port (here 41873):

```bash
curl -i http://127.0.0.1:41873/about
```

The program runs until you stop it (Ctrl+C). Use `make CC=g++` to build with g++.

Tests, as CI runs them (`.github/workflows/ci.yml`):

```bash
make test
```

```bash
make e2e
```

`make test` runs the unit tests: ports, request routing, the relay over socketpairs (including a three-hop encrypted chain with a tap between hops) and the encryption. `make e2e` starts `bin/main` with 1, 2 and 5 hops and sends requests through the chain with curl.

## Scaling and next steps

Everything here is a proposal; none of it is built. The repository holds no load measurements, so the limits are read from the code.

### Limits visible in the code

| Where | What limits it | Proposed step |
|---|---|---|
| Each hop (`ProxyServer::Start`) | Accepts and serves one connection at a time, so one slow client holds the whole chain. | A thread per connection to start with, then an event loop (`epoll`) or a thread pool. |
| No timeouts | A client that connects and sends nothing holds a hop forever. | Read and idle timeouts per connection. |
| `HttpServer` | One connection at a time, and one `recv` per request: a request longer than 4095 bytes, or one that arrives in two pieces, is cut off. | Read until the end of the headers (`\r\n\r\n`), with a size limit; serve connections concurrently. |
| One process | All hops, all keys and the server are in one process on one machine, so the chain hides nothing from that machine. | One process per hop with its address in configuration, then hops on different machines. |
| Keys | Fixed per hop for the life of the process, handed over in memory, no replay protection inside a connection. | A handshake per connection (RSA as planned, or X25519) that gives per-connection keys, then counter nonces that also catch replayed or reordered frames. |
| Ports | Random ports can collide with a port already in use, which stops the start-up. | Bind port 0 and read the port the kernel chose with `getsockname`. |
| Port 8080 | The server's port is fixed and listens on every interface, so it can be reached directly, around the chain. | Bind `127.0.0.1`, and make the port configurable. |
| Pages | Read from disk on every request. | Read the three pages once at start-up. |

### Next steps from the roadmap

- Key exchange between the entry and each later hop (Phase 3).
- A client that builds its own layers, so the entry hop no longer sees the plaintext (onion routing, Phase 4).
- SOCKS5, so the chain can reach any destination instead of the built-in server (Phase 4).
