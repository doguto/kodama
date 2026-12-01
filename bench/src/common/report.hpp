#pragma once
#include <string>

#include "common/measure.hpp"

// 結果を CSV で標準出力に書く
void print_header();
void print_row(const char* group, const std::string& label, int n, Result btcpp, Result kodama);
