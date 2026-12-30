# Spore C++ client library

`spore_cpp` is a thin C++17 wrapper over `spore_c`. It owns C handles with RAII
and uses the same transport, wire format, and error results as the C library.
The public header is `spore_cpp.h`, and the namespace is `spore::cpp`.

## Build

From the repository root:

```sh
make -C spore_cpp release     # release static and shared libraries
make -C spore_cpp debug       # debug libraries, with _d suffixes
make -C spore_cpp check       # run the offline example, statically and dynamically linked
make -C spore_cpp clean       # remove only C++ wrapper outputs
```

The Makefile detects Linux, macOS, and GNU-compatible Windows toolchains on
x86-64 and ARM64. On macOS, install Xcode Command Line Tools; on Windows, use
GNU Make 4.3 or later and PowerShell. The build automatically builds the
matching `spore_c` and parser archives. Outputs go in `../dist`.

Compile applications as C++17 with `spore_cpp/include` and `spore_c/include`
on the header search path. For example, on Linux, this links the
[quickstart](examples/quickstart.cpp) statically:

```sh
c++ -std=c++17 -Ispore_cpp/include -Ispore_c/include \
    spore_cpp/examples/quickstart.cpp \
    dist/libspore_cpp.a dist/libspore_c.a dist/libspore_parser.a \
    -pthread -o dist/spore_cpp_quickstart
./dist/spore_cpp_quickstart
```

For shared linking, use `libspore_cpp.so` on Linux, `libspore_cpp.dylib` on
macOS, or the `libspore_cpp.dll.a` import library on Windows. The shared
wrapper already links in the C client and parser. Put the shared library on
your application's runtime library search path (or put `spore_cpp.dll`
alongside the executable on Windows). Windows static consumers also link
`-lws2_32`. Use all three `_d` archives when linking the debug build statically.

## Use

```cpp
#include "spore_cpp.h"
#include <iostream>

namespace sp = spore::cpp;

int main()
{
    sp::Client client("example");
    client.register_request_handler([](spore_client_t* native, const spore_request_t* raw) {
        sp::RequestView request(raw);
        auto reply = sp::Response::from_request(request);
        reply.add_arg("text", request.arg("text"));
        sp::ClientRef(native).send(reply);
    });
    client.connect();
    if (!client.is_connected())
    {
        std::cerr << client.error_code() << ": " << client.error_what() << '\n';
        return 1;
    }
    client.listen();
}
```

- `Client` owns the connection; `ClientRef` borrows it. Stop and join any
  external listener thread before destroying the client. The C callback
  signatures accept free functions or captureless lambdas. Register handlers
  before starting `listen()`. Handler tokens belong to the client and can
  be removed with `unregister_handler()`.
- Builders (`Request`, `Response`, `ResponseError`, `Publish`, `Witness`, and
  `Watch`) are move-only. Use `.view()` to inspect one, or pass the builder
  directly to `send()`. Views, serialized text, and lists of argument names or
  flags borrow storage: copy the strings to keep them past a mutation,
  destruction, or callback return. An absent argument and an empty argument
  both read as empty; use `arg_ids()` to distinguish them.
- `from_raw()` throws `std::invalid_argument` if the C parser cannot construct
  that message type. For a raw response use `ResponseError::from_raw()` if the
  wire response has the error flag. NUL bytes in inputs to C-string APIs and
  invalid watch builders also throw `std::invalid_argument`.
- `send_and_wait()` returns `false` on failure or timeout. On success read
  `request.view().response()`. It requires a handle and a running listener;
  do not call it from a normal message handler. The ready handler runs on a
  separate thread.
- Watch operations and stream operations return C result codes. For example,
  `auto [result, stream] = client.open_stream(request, {"output"});` gives
  you an owned stream on `SPORE_STREAM_OK`. Close its fields before completing
  it. Keep the client alive until the stream is destroyed; destroying the
  stream does not send a terminal frame.
- Use `native_handle()` for APIs that are not wrapped. The returned handle
  is borrowed; do not destroy it. See the [C quick reference](../spore_c/README.md)
  for protocol and callback details.
