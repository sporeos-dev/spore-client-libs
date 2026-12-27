# Go starter node

Copy this directory. With Go 1.25+ and a C/C++ toolchain, build the client libraries in their checkout and then build this example from the copied directory:

```sh
make -C /path/to/spore-client-libs/parser release
make -C /path/to/spore-client-libs/spore_c release
go mod edit -replace github.com/sporeos-dev/spore-client-libs/spore_go=/path/to/spore-client-libs/spore_go
CGO_ENABLED=1 go build -o spore-template-go .
```

With the hub running, install and grant the two state permissions from the manifest:

```sh
spore dev.sporeos.SPORE.node.install "path=\"$PWD/node.manifest.spore.yaml\""
spore dev.sporeos.SPORE.permission.grant node=com.example.template.go capability=dev.sporeos.SPORE.state.retrieve soft
spore dev.sporeos.SPORE.permission.grant node=com.example.template.go capability=dev.sporeos.SPORE.state.persist soft
./spore-template-go
```

From another terminal:

```sh
spore com.example.template.go.hello
# ... ok text="Hello from Go" ...
```

The ready callback loads `greeting` from hub state and saves the default only if the key is missing. Rename the node ID in [main.go](main.go) and [the manifest](node.manifest.spore.yaml), and change the module name in [go.mod](go.mod) when starting a new project.
