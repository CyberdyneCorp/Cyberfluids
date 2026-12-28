# C

The header [`cyberfluids/capi.h`](../../include/cyberfluids/capi.h) documents every function. Link
against `cyberfluids_c`. Use this interface to call the engine from C or to write a binding for another
language.

There are three groups of functions:

- `cf_sim_*` works with every solver through one kind of handle, which describes its own fields and
  diagnostics. Prefer it for new code.
- `cf_wave_tank_*` is the [wave tank](../models/wave-tank.md) with a floating body, in SI units.
- `cf_cavity2d_*` and `cf_wind_tunnel_*` also belong to one solver each. The Python and Swift bindings use
  them.

```c
#include <stdio.h>
#include <stdlib.h>

#include <cyberfluids/capi.h>

int main(void) {
    cf_sim *sim = cf_sim_create_shan_chen(64, 64, /*omega=*/1.0, /*g=*/-5.0, /*rho0=*/1.0,
                                          /*noise=*/0.01);
    if (!sim || cf_sim_run(sim, 1000) != 0) {
        fprintf(stderr, "%s\n", cf_last_error());
        return 1;
    }
    for (int i = 0; i < cf_sim_diagnostic_count(sim); ++i)
        printf("%s = %g\n", cf_sim_diagnostic_name(sim, i), cf_sim_diagnostic(sim, i));

    double *density = malloc(64 * 64 * sizeof *density);
    if (cf_sim_read_slice(sim, /*field=*/0, /*axis=*/2, /*index=*/0, density) == 0)
        printf("%s at (10, 20) = %g\n", cf_sim_field_name(sim, 0), density[10 * 64 + 20]);

    free(density);
    cf_sim_destroy(sim);
    return 0;
}
```

## Rules

- Constructors return `NULL` on failure, and functions that return `int` a value of -1.
  `cf_last_error()` then holds the reason, separately for each thread.
- Release every handle with its `destroy` function.
- Names returned by the library stay valid as long as the handle.
- A handle may move between threads, but only one thread may use it at a time.
- The library carries its major version in its name (`libcyberfluids_c.so.0`). Before version 1.0,
  minor versions may change the interface.
