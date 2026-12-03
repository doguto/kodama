#include "common/report.hpp"

#include <cstdio>
#include <string>

#include "common/measure.hpp"

void print_header() { std::printf("group,label,n,btcpp_ns,btcpp_allocs,kodama_ns,kodama_allocs,speedup\n"); }

void print_row(const char* group, const std::string& label, int size, Result btcpp, Result kodama) {
  std::printf(
      "%s,%s,%d,%.1f,%.2f,%.1f,%.2f,%.1fx\n",
      group,
      label.c_str(),
      size,
      btcpp.nanoseconds,
      btcpp.allocations,
      kodama.nanoseconds,
      kodama.allocations,
      btcpp.nanoseconds / kodama.nanoseconds);
  std::fflush(stdout);
}
