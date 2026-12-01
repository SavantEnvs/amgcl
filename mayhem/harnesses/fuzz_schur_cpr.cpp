// MatrixMarket matrix + pressure mask -> preconditioner::schur_pressure_correction or
// preconditioner::cpr (examples/schur_pressure_correction.cpp, examples/cpr.cpp).
// Byte 0: variant (bit 0: schur / cpr) and mask kind; byte 1: mask parameter / CPR block size.
// The rest of the input is the .mtx file.
#include <exception>
#include <string>
#include <tuple>
#include <vector>

#include <boost/property_tree/ptree.hpp>

#include <amgcl/backend/builtin.hpp>
#include <amgcl/adapter/crs_tuple.hpp>
#include <amgcl/make_solver.hpp>
#include <amgcl/amg.hpp>
#include <amgcl/preconditioner/runtime.hpp>
#include <amgcl/preconditioner/schur_pressure_correction.hpp>
#include <amgcl/preconditioner/cpr.hpp>
#include <amgcl/relaxation/as_preconditioner.hpp>
#include <amgcl/solver/runtime.hpp>
#include <amgcl/coarsening/runtime.hpp>
#include <amgcl/relaxation/runtime.hpp>
#include <amgcl/io/mm.hpp>

#include "fuzz_common.hpp"

typedef amgcl::backend::builtin<double> Backend;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2) return -1;
    const uint8_t sel = data[0], arg = data[1];
    fuzz::TmpFile f(data + 2, size - 2);
    try {
        std::vector<ptrdiff_t> ptr, col;
        std::vector<double> val;
        size_t n, m;
        amgcl::io::mm_reader r(f.path);
        std::tie(n, m) = r(ptr, col, val);
        if (!fuzz::solvable_crs(n, m, ptr, col)) return 0;

        boost::property_tree::ptree prm;
        prm.put("solver.type", "fgmres");
        prm.put("solver.maxiter", 30);
        std::vector<double> rhs(n, 1.0), x(n, 0.0);

        if ((sel & 1) == 0) {
            // The mask patterns of examples/schur_pressure_correction.cpp --pmask:
            // "%<start>:<stride>", "<k" (first k rows), ">k" (rows from k on).
            std::string pattern;
            switch ((sel >> 1) % 3) {
                case 0: pattern = "%" + std::to_string(arg % 10) + ":" + std::to_string(arg / 10 % 9 + 1); break;
                case 1: pattern = "<" + std::to_string(arg); break;
                case 2: pattern = ">" + std::to_string(arg); break;
            }
            prm.put("precond.pmask_size", n);
            prm.put("precond.pmask_pattern", pattern);
            prm.put("precond.approx_schur", (sel >> 3) & 1);
            prm.put("precond.adjust_p", (sel >> 4) % 3);
            prm.put("precond.simplec_dia", (sel >> 6) & 1);
            prm.put("precond.usolver.solver.maxiter", 5);
            prm.put("precond.psolver.solver.maxiter", 5);
            typedef amgcl::make_solver<
                amgcl::runtime::preconditioner<Backend>,
                amgcl::runtime::solver::wrapper<Backend>
                > SubSolver;
            typedef amgcl::make_solver<
                amgcl::preconditioner::schur_pressure_correction<SubSolver, SubSolver>,
                amgcl::runtime::solver::wrapper<Backend>
                > Solver;
            Solver solve(std::tie(n, ptr, col, val), prm);
            solve(rhs, x);
        } else {
            prm.put("precond.block_size", arg % 8 + 1);
            if (sel & 2) prm.put("precond.active_rows", n / 2);
            typedef amgcl::amg<Backend, amgcl::runtime::coarsening::wrapper,
                    amgcl::runtime::relaxation::wrapper> PPrecond;
            typedef amgcl::relaxation::as_preconditioner<Backend,
                    amgcl::runtime::relaxation::wrapper> SPrecond;
            typedef amgcl::make_solver<
                amgcl::preconditioner::cpr<PPrecond, SPrecond>,
                amgcl::runtime::solver::wrapper<Backend>
                > Solver;
            Solver solve(std::tie(n, ptr, col, val), prm);
            solve(rhs, x);
        }
    } catch (const std::exception &) {
    }
    return 0;
}
