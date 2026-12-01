// MatrixMarket matrix -> adapter::zero_copy -> amg, either scalar or with a block value type via
// adapter::block_matrix<static_matrix<double,B,B>> (examples/solver.cpp -b, examples/block_crs.cpp).
// Byte 0 picks the variant; the rest of the input is the .mtx file.
#include <exception>
#include <tuple>
#include <vector>

#include <amgcl/backend/builtin.hpp>
#include <amgcl/adapter/zero_copy.hpp>
#include <amgcl/adapter/block_matrix.hpp>
#include <amgcl/value_type/static_matrix.hpp>
#include <amgcl/make_solver.hpp>
#include <amgcl/amg.hpp>
#include <amgcl/coarsening/aggregation.hpp>
#include <amgcl/coarsening/smoothed_aggregation.hpp>
#include <amgcl/relaxation/ilu0.hpp>
#include <amgcl/relaxation/spai0.hpp>
#include <amgcl/solver/cg.hpp>
#include <amgcl/solver/bicgstab.hpp>
#include <amgcl/io/mm.hpp>

#include "fuzz_common.hpp"

template <int B, class Matrix>
static void block_solve(const Matrix &A, size_t n) {
    typedef amgcl::static_matrix<double, B, B> value_type;
    typedef amgcl::static_matrix<double, B, 1> rhs_type;
    typedef amgcl::backend::builtin<value_type> Backend;
    typedef amgcl::make_solver<
        amgcl::amg<Backend, amgcl::coarsening::aggregation, amgcl::relaxation::ilu0>,
        amgcl::solver::bicgstab<Backend>
        > Solver;
    typename Solver::params prm;
    prm.solver.maxiter = 50;
    Solver solve(amgcl::adapter::block_matrix<value_type>(*A), prm);
    std::vector<rhs_type> rhs(n / B, amgcl::math::constant<rhs_type>(1.0));
    std::vector<rhs_type> x(n / B, amgcl::math::zero<rhs_type>());
    solve(rhs, x);
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 1) return -1;
    const int variant = data[0] % 4;
    fuzz::TmpFile f(data + 1, size - 1);
    try {
        std::vector<ptrdiff_t> ptr, col;
        std::vector<double> val;
        size_t n, m;
        amgcl::io::mm_reader r(f.path);
        std::tie(n, m) = r(ptr, col, val);

        // zero_copy / zero_copy_direct accept n == 0 (upstream b6198846a2); exercise them on
        // every matrix the reader accepts, before the solver's contract is checked.
        auto Az = amgcl::adapter::zero_copy(n, m, ptr.data(), col.data(), val.data());
        auto Ad = amgcl::adapter::zero_copy_direct(n, m, ptr.data(), col.data(), val.data());
        (void)Ad;

        if (!fuzz::solvable_crs(n, m, ptr, col)) return 0;

        if (variant == 0) {
            typedef amgcl::backend::builtin<double> Backend;
            typedef amgcl::make_solver<
                amgcl::amg<Backend, amgcl::coarsening::smoothed_aggregation, amgcl::relaxation::spai0>,
                amgcl::solver::cg<Backend>
                > Solver;
            Solver::params prm;
            prm.solver.maxiter = 50;
            Solver solve(*Az, prm);
            std::vector<double> rhs(n, 1.0), x(n, 0.0);
            solve(rhs, x);
            return 0;
        }
        // block_matrix requires the size to be divisible by the block size (its documented
        // precondition, checked with amgcl::precondition — so no pre-filter here).
        switch (variant) {
            case 1: block_solve<2>(Az, n); break;
            case 2: block_solve<3>(Az, n); break;
            case 3: block_solve<4>(Az, n); break;
        }
    } catch (const std::exception &) {
    }
    return 0;
}
