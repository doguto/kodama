#pragma once
#include <string>

#include "common/measure.hpp"

void print_header();
void print_row(const char* group, const std::string& label, int size, Result btcpp, Result kodama);
