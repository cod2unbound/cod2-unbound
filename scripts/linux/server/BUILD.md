# Packaging the Linux servers

Use the two existing `cod2_lnxded` targets from the same source revision.
See [Linux builds](../../../docs/linux.md) for the edition flags. A
server-only build can omit `-DCOD2_LINUX_CLIENT=ON` and the client SDK.
Use shared system zlib for both builds and shared system libcurl for
CoD2x. Keep the unstripped inputs for diagnostics.

Run on Linux x86-64 with Bash, GNU binutils, coreutils, sed, grep, awk,
GNU tar and gzip. Set `SOURCE_DATE_EPOCH` to the same source timestamp
when compiling and packaging. Archive reproducibility assumes identical
inputs and tools. Use two new output directories to compare the results.

```sh
export SOURCE_DATE_EPOCH=1704067200
for pass in a b; do
    bash scripts/linux/server/package.sh 0.7.0 \
        build/linux-plain/cod2_lnxded build/linux-codx/cod2_lnxded \
        "output/linux-server-$pass" || exit 1
done
name=CoD2-Unbound-0.7.0-linux-x86_64-server
cmp "output/linux-server-a/$name.tar.gz" "output/linux-server-b/$name.tar.gz"
```

The packager uses only explicitly named files. It removes debug sections
from copies, checks the ELF interpreter and direct dependencies, records
required symbol versions, then hashes the payload and the archive. It
does not run either input, copy system libraries or fetch anything.

## Check a package locally

Use an isolated guest with only loopback networking. Extract and verify
the archive as described in [README.md](README.md). From the repository
root, set `package` to the extracted directory and `game` to a read-only
licensed 1.3 data directory. Use fresh output paths for every check.

```sh
for edition in plain codx; do
    python3 -IB tests/linux/server.py "$package/engine/$edition/cod2_lnxded" \
        --data "$game" --output "output/server-check-$edition" || exit 1
done
```

The check uses a private home, points CoD2x services at loopback, checks
the server’s response on two maps and asks it to quit. Also check the
sample config using the local start command in README.md in that guest,
with the same loopback environment as the test. The console should show
the requested bind address and the first map before you advance it.
