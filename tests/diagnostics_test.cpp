#include <cstdio>
#include "diagnostics.h"

static int failures = 0;

#define CHECK(cond) \
   do { if (!(cond)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

int main()
{
   CHECK(current_diagnostics().empty());

   report_failure("CPU", "read failed: {}", 5);
   report_failure("GPU", "no sample");
   auto listed = current_diagnostics();
   CHECK(listed.size() == 2);
   CHECK(listed[0].component == "CPU" && listed[0].message == "read failed: 5");

   report_failure("CPU", "read failed: {}", 6);
   listed = current_diagnostics();
   CHECK(listed.size() == 2);
   CHECK(listed[0].message == "read failed: 6");

   clear_diagnostic("CPU");
   listed = current_diagnostics();
   CHECK(listed.size() == 1 && listed[0].component == "GPU");

   clear_diagnostic("CPU");
   CHECK(current_diagnostics().size() == 1);

   clear_diagnostic("GPU");
   CHECK(current_diagnostics().empty());

   return failures == 0 ? 0 : 1;
}
