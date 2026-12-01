// Shared helpers for the amgcl fuzz harnesses.
//
// amgcl's readers (amgcl/io/mm.hpp, amgcl/io/binary.hpp) take a file NAME and open it with
// std::ifstream, so each input is written to a private temp file under $TMPDIR (fallback /tmp)
// and removed again after the iteration. Nothing else is kept between iterations.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>
#include <unistd.h>

namespace fuzz {

struct TmpFile {
    std::string path;
    TmpFile(const uint8_t *data, size_t size) {
        const char *t = getenv("TMPDIR");
        std::string tmpl = std::string(t && *t ? t : "/tmp") + "/amgcl_fuzz_XXXXXX";
        std::vector<char> buf(tmpl.begin(), tmpl.end());
        buf.push_back('\0');
        int fd = mkstemp(buf.data());
        if (fd < 0) abort();
        size_t off = 0;
        while (off < size) {
            ssize_t w = write(fd, data + off, size - off);
            if (w <= 0) abort();
            off += static_cast<size_t>(w);
        }
        close(fd);
        path = buf.data();
    }
    ~TmpFile() { unlink(path.c_str()); }
};

// The solvers take a CRS matrix and require (backend::crs / adapter::crs_tuple contract) a square
// matrix whose row pointer is non-decreasing with ptr[0] == 0 and whose column indices lie in
// [0, ncols). mm_reader only drops out-of-range ROWS; it stores any column it reads, so a matrix
// from it is checked against that contract before it is handed to a solver. kMaxRows bounds the
// size of the system the harness solves (throughput cap, not a crash filter).
static const ptrdiff_t kMaxRows = 4096;

template <class Idx>
bool solvable_crs(size_t n, size_t m, const std::vector<Idx> &ptr, const std::vector<Idx> &col) {
    if (n != m || n == 0 || static_cast<ptrdiff_t>(n) > kMaxRows) return false;
    if (ptr.size() != n + 1 || ptr[0] != 0) return false;
    for (size_t i = 0; i < n; ++i) if (ptr[i] > ptr[i + 1]) return false;
    if (static_cast<size_t>(ptr[n]) != col.size()) return false;
    for (Idx c : col) if (c < 0 || static_cast<size_t>(c) >= m) return false;
    return true;
}

} // namespace fuzz
