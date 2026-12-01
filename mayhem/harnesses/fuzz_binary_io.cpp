// amgcl binary CRS / dense readers (amgcl/io/binary.hpp) -> mm_write, as examples/bin2mm.cpp does.
// Byte 0 selects the reader; the rest of the input is the binary file.
#include <exception>
#include <vector>

#include <amgcl/io/binary.hpp>
#include <amgcl/io/mm.hpp>
#include <amgcl/adapter/crs_tuple.hpp>

#include "fuzz_common.hpp"

// read_crs / read_dense size their vectors straight from the header (v.resize(n*m), ptr/col/val
// from n and ptr[n]); amgcl documents no bound on these. Under libFuzzer's default malloc limit
// (= rss_limit, 2 GB) a header just under it is allocated and zero-filled, so most of the run went
// to memset-ing huge buffers (31 inputs/s on Mayhem). Lower the cap for this target so an oversized
// header fails fast as one libFuzzer OOM finding. This changes only the fuzzer's limit, not which
// inputs reach the library. libFuzzer parses its flags after LLVMFuzzerInitialize, so the flag is
// appended here (last occurrence wins). LLVMFuzzerRunDriver is defined only by libFuzzer; the
// -standalone reproducer (whose argv are input files) leaves it null and is not touched.
extern "C" __attribute__((weak)) int LLVMFuzzerRunDriver(int *, char ***,
                                                         int (*)(const uint8_t *, size_t));

extern "C" int LLVMFuzzerInitialize(int *argc, char ***argv) {
    if (!LLVMFuzzerRunDriver) return 0;
    static std::vector<char *> args;
    static char malloc_limit[] = "-malloc_limit_mb=256";
    args.assign(*argv, *argv + *argc);
    args.push_back(malloc_limit);
    args.push_back(nullptr);
    *argc = static_cast<int>(args.size()) - 1;
    *argv = args.data();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 1) return -1;
    const uint8_t mode = data[0];
    fuzz::TmpFile f(data + 1, size - 1);
    try {
        if (mode & 1) {
            size_t n, m;
            amgcl::io::dense_size(f.path, n, m);
            std::vector<double> v;
            amgcl::io::read_dense(f.path, n, m, v);
            amgcl::io::mm_write("/dev/null", v.data(), n, m);
        } else {
            ptrdiff_t n0 = amgcl::io::crs_size<ptrdiff_t>(f.path);
            (void)n0;
            ptrdiff_t n;
            std::vector<ptrdiff_t> ptr, col;
            std::vector<double> val;
            amgcl::io::read_crs(f.path, n, ptr, col, val);
            amgcl::io::mm_write("/dev/null", std::tie(n, ptr, col, val));
        }
    } catch (const std::exception &) {
    }
    return 0;
}
