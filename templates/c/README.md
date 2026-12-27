# C starter node

Copy this directory. Build the client libraries in their checkout, then build this example from the copied directory:

```sh
make -C /path/to/spore-client-libs/parser release
make -C /path/to/spore-client-libs/spore_c release
make SPORE_CLIENT_LIBS=/path/to/spore-client-libs
```

The [Makefile](Makefile) picks a `Makefile.<os>-<arch>` for Linux, macOS, or Windows
on x86-64 or ARM64. Put platform-specific settings there; shared build rules
live in [Makefile.common](Makefile.common). Use libraries built for the same
platform. On Windows, use a GNU-compatible toolchain and set `app` in the
[manifest](node.manifest.spore.yaml) to `./spore-template-c.exe` before installing.

With the hub running, install and grant the two state permissions from the manifest:

```sh
spore dev.sporeos.SPORE.node.install "path=\"$PWD/node.manifest.spore.yaml\""
spore dev.sporeos.SPORE.permission.grant node=com.example.template.c capability=dev.sporeos.SPORE.state.retrieve soft
spore dev.sporeos.SPORE.permission.grant node=com.example.template.c capability=dev.sporeos.SPORE.state.persist soft
./spore-template-c
```

From another terminal:

```sh
spore com.example.template.c.hello
# ... ok text="Hello from C" ...
```

The ready callback loads `greeting` from hub state and saves the default only if the key is missing. Rename the node ID in [main.c](main.c) and [the manifest](node.manifest.spore.yaml) when starting a new project.
