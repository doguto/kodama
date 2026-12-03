#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// ブラックボードの変数名と初期値。ベンチマークのツリーは int の変数しか使わない
using Variables = std::vector<std::pair<std::string, int64_t>>;
