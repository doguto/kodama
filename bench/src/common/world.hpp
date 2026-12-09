#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

// BT.CPP・kodama 以外のエンジンが読み書きする変数. ノードは構築時に名前を添字に変え、添字で読み書きする
struct World {
  std::vector<int64_t> values;
  std::unordered_map<std::string, std::size_t> indices;

  // tick した回数. halt のないライブラリで、中断されたノードを次に入ったときに最初からやり直すために使う
  uint64_t tick = 0;

  std::size_t index(const std::string& key) {
    auto [iterator, inserted] = indices.try_emplace(key, values.size());
    if (inserted) values.push_back(0);
    return iterator->second;
  }

  int64_t& operator[](std::size_t index) { return values[index]; }
  int64_t operator[](std::size_t index) const { return values[index]; }
};
