#include "common/report.hpp"

#include <cstdio>
#include <string>

#include "common/measure.hpp"

void print_header() { std::printf("group,label,n,btcpp_ns,btcpp_allocs,kodama_ns,kodama_allocs,speedup\n"); }

void print_row(const char* group, const std::string& label, int n, Result btcpp, Result kodama) {
  std::printf("%s,%s,%d,%.1f,%.2f,%.1f,%.2f,%.1fx\n", group, label.c_str(), n, btcpp.ns, btcpp.allocs, kodama.ns,
              kodama.allocs, btcpp.ns / kodama.ns);
  std::fflush(stdout);
}
