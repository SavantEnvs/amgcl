// MatrixMarket sparse matrix -> amgcl::make_solver<amg<builtin>, bicgstab> (as examples/solver.cpp -A).
#include <exception>
#include <tuple>
#include <vector>

#include <amgcl/backend/builtin.hpp>
#include <amgcl/adapter/crs_tuple.hpp>
#include <amgcl/make_solver.hpp>
#include <amgcl/amg.hpp>
#include <amgcl/coarsening/smoothed_aggregation.hpp>
#include <amgcl/relaxation/spai0.hpp>
#include <amgcl/solver/bicgstab.hpp>
#include <amgcl/io/mm.hpp>

#include "fuzz_common.hpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    fuzz::TmpFile f(data, size);
    try {
        std::vector<ptrdiff_t> ptr, col;
        std::vector<double> val;
        size_t n, m;
        amgcl::io::mm_reader r(f.path);
        std::tie(n, m) = r(ptr, col, val);
        if (!fuzz::solvable_crs(n, m, ptr, col)) return 0;

        typedef amgcl::backend::builtin<double> Backend;
        typedef amgcl::make_solver<
            amgcl::amg<Backend, amgcl::coarsening::smoothed_aggregation, amgcl::relaxation::spai0>,
            amgcl::solver::bicgstab<Backend>
            > Solver;
        Solver::params prm;
        prm.solver.maxiter = 50;
        Solver solve(std::tie(n, ptr, col, val), prm);
        std::vector<double> rhs(n, 1.0), x(n, 0.0);
        solve(rhs, x);
    } catch (const std::exception &) {
    }
    return 0;
}
