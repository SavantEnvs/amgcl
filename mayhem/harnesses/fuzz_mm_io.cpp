// MatrixMarket reader, every value-type path (sparse/dense x real/complex/integer, row subsets)
// + mm_write round trip, as examples/mm2bin.cpp does. Bytes 0-1 pick an optional row subset;
// the rest of the input is the .mtx file.
#include <complex>
#include <exception>
#include <tuple>
#include <vector>

#include <amgcl/io/mm.hpp>
#include <amgcl/adapter/crs_tuple.hpp>
#include <amgcl/value_type/complex.hpp>

#include "fuzz_common.hpp"

template <class Val>
static void sparse(amgcl::io::mm_reader &r, ptrdiff_t beg, ptrdiff_t end) {
    std::vector<ptrdiff_t> ptr, col;
    std::vector<Val> val;
    size_t n, m;
    std::tie(n, m) = r(ptr, col, val, beg, end);
    amgcl::io::mm_write("/dev/null", std::tie(n, ptr, col, val));
}

template <class Val>
static void dense(amgcl::io::mm_reader &r, ptrdiff_t beg, ptrdiff_t end) {
    std::vector<Val> val;
    size_t n, m;
    std::tie(n, m) = r(val, beg, end);
    amgcl::io::mm_write("/dev/null", val.data(), n, m);
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2) return -1;
    // 0xff means "whole matrix" (-1), as the readers' default arguments.
    ptrdiff_t beg = data[0] == 0xff ? -1 : data[0];
    ptrdiff_t end = data[1] == 0xff ? -1 : data[1];
    fuzz::TmpFile f(data + 2, size - 2);
    try {
        amgcl::io::mm_reader r(f.path);
        if (r.is_sparse()) {
            if (r.is_complex())      sparse<std::complex<double>>(r, beg, end);
            else if (r.is_integer()) sparse<int>(r, beg, end);
            else                     sparse<double>(r, beg, end);
        } else {
            if (r.is_complex())      dense<std::complex<double>>(r, beg, end);
            else if (r.is_integer()) dense<int>(r, beg, end);
            else                     dense<double>(r, beg, end);
        }
    } catch (const std::exception &) {
    }
    return 0;
}
