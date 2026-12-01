// JSON solver configuration -> make_solver<runtime::preconditioner<builtin>, runtime::solver::wrapper>
// (examples/solver.cpp -P / --prm-file): boost::property_tree::read_json, then every runtime
// coarsening / relaxation / solver selected by the config is set up and run over a fixed
// 3D Poisson matrix (tests/sample_problem.hpp, 6x6x6 = 216 rows).
#include <cstdlib>
#include <exception>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include <boost/property_tree/ptree.hpp>
#include <boost/property_tree/json_parser.hpp>

#include <amgcl/backend/builtin.hpp>
#include <amgcl/adapter/crs_tuple.hpp>
#include <amgcl/make_solver.hpp>
#include <amgcl/preconditioner/runtime.hpp>
#include <amgcl/solver/runtime.hpp>
#include <amgcl/coarsening/runtime.hpp>
#include <amgcl/relaxation/runtime.hpp>

#include "../../tests/sample_problem.hpp"
#include "fuzz_common.hpp"

namespace pt = boost::property_tree;

// Some parameters are raw caller pointers passed through the ptree as void* (nullspace "B",
// schur "pmask", cpr_drs "weights"; amgcl/coarsening/tentative_prolongation.hpp,
// preconditioner/schur_pressure_correction.hpp, preconditioner/cpr_drs.hpp). A config naming them
// hands the library an arbitrary address, which is outside its contract. Integer sizes (Krylov
// subspace M, ILU(k) fill level, maxiter, coarse_enough, ...) are bounded so one input cannot ask
// for gigabytes or minutes: a throughput cap, not a crash filter.
static bool acceptable(const pt::ptree &t) {
    for (const auto &kv : t) {
        const std::string &k = kv.first;
        if (k == "B" || k == "pmask" || k == "weights") return false;
        const std::string &v = kv.second.data();
        if (!v.empty()) {
            char *end = nullptr;
            double d = std::strtod(v.c_str(), &end);
            if (end != v.c_str() && (d > 1000 || d < -1000)) return false;
        }
        if (!acceptable(kv.second)) return false;
    }
    return true;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    static std::vector<ptrdiff_t> ptr, col;
    static std::vector<double> val, rhs0;
    static ptrdiff_t n = sample_problem(6, val, col, ptr, rhs0);  // read-only after init

    pt::ptree prm;
    try {
        std::istringstream is(std::string(reinterpret_cast<const char *>(data), size));
        pt::read_json(is, prm);
    } catch (const std::exception &) {
        return -1;
    }
    if (!acceptable(prm)) return -1;

    try {
        typedef amgcl::backend::builtin<double> Backend;
        typedef amgcl::make_solver<
            amgcl::runtime::preconditioner<Backend>,
            amgcl::runtime::solver::wrapper<Backend>
            > Solver;
        Solver solve(std::tie(n, ptr, col, val), prm);
        std::vector<double> rhs(rhs0), x(n, 0.0);
        solve(rhs, x);
    } catch (const std::exception &) {
    }
    return 0;
}
