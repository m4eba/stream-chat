// parakeet.cpp links to ggml's CPU backend. Here the best one for the computer is
// loaded while running, so these functions find it instead.
#include "exact_matvec.hpp"
#include <ggml-backend.h>

// The backend has functions with the same names, which must keep calling its own
#define INTERNAL extern "C" __attribute__((visibility("hidden")))

INTERNAL ggml_backend_t ggml_backend_cpu_init()
{
    return ggml_backend_init_by_type(GGML_BACKEND_DEVICE_TYPE_CPU, nullptr);
}

INTERNAL bool ggml_backend_is_cpu(ggml_backend_t backend)
{
    return backend && ggml_backend_dev_type(ggml_backend_get_device(backend)) == GGML_BACKEND_DEVICE_TYPE_CPU;
}

INTERNAL void ggml_backend_cpu_set_n_threads(ggml_backend_t backend, int threads)
{
    const ggml_backend_reg_t registry = ggml_backend_dev_backend_reg(ggml_backend_get_device(backend));
    const auto set = reinterpret_cast<ggml_backend_set_n_threads_t>(
        ggml_backend_reg_get_proc_address(registry, "ggml_backend_set_n_threads"));
    if (set) set(backend, threads);
}

// Theirs makes batches return the same bits as single columns, which nothing here needs
ggml_tensor* pk::mul_mat_cols_exact(ggml_context* context, ggml_tensor* weights, ggml_tensor* columns)
{
    return ggml_mul_mat(context, weights, columns);
}
