# Contributing

Thanks for wanting to help. Bug reports, fixes and new features are all welcome.
There is no contributor agreement to sign: under section 5 of the Apache Licence
2.0, anything you submit for inclusion is covered by the project's own licence.

## Reporting a bug

Open an issue and include the STM32 you are using, the module and its firmware
version (`cell.info.model` and `cell.info.version`), what you changed in
`cell_config.h`, the RTOS set in your `osal_config.h`, the error value you got back
with `cell.data.error`, and the smallest piece of code that shows the problem. What
`atc_trace_cb()` sees helps more than anything. A failing test is even better, see
below.

Take phone numbers, passwords and the IMEI out of it first.

## Making a change

1. Add or update a test that fails before your change and passes after it. Each part
   has its own file, `test/test_sms.c` for the messages and so on. `test/fake_module.c`
   is a module with a UART, a SIM card, a network, servers and a clock, so most of what
   can go wrong can be tested without hardware. If a change cannot be covered by a
   test, say why in the pull request.
2. Run the tests:

   ```bash
   python test/run_tests.py
   ```

   They run for every module and every way to power it.

3. Match the existing code style. The short version: 4 spaces and no tabs, Allman
   braces, `snake_case`, every file scope name prefixed with `cell_`, a Doxygen
   block on every public function, section banners at 103 columns, and comments
   in plain 7-bit ASCII with no em dashes. A `.clang-format` in the project root
   handles the mechanical parts:

   ```bash
   clang-format -i src/*.c src/*.h
   ```

4. Nothing RTOS specific belongs here: it goes in osal.

## Another module

What differs between modules is in `cell_sim800.c`, `cell_sim7600.c` and
`cell_quectel.c`, and nowhere else. A new family is a new file with the same
`cell_module_` functions, a `CELL_MODULE_` name in `cell.h`, and its times and folder in
`cell_priv.h`. Teach `test/fake_module.c` its commands as the maker's manual has them,
and name the manual in the pull request.

## What CI checks

Every pull request runs two jobs, and both must be green:

- the full test suite on Ubuntu, with `-Wall -Wextra -Wpedantic -Werror -Wundef`
- a cross compile with the same warning settings, against the real atc and osal, for
  Cortex-M0, M0+, M4, M7 and M33 with each RTOS, and for each module with the parts
  switched on and off

Warnings are errors, so a build that warns will not merge.

## Questions

Open an issue, or reach me at nima.askari@gmail.com.
