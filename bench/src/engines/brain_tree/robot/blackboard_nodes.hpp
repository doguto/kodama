#pragma once
#include <BrainTree.h>

#include <string>
#include <utility>

// ブラックボードを見る条件と、書き換える葉. BrainTree には条件式もスクリプトもないので C++ で書く
namespace brain_tree_engine::robot {

// bool が value なら Success
struct IsBool : BrainTree::Leaf {
  IsBool(BrainTree::Blackboard::Ptr blackboard, std::string key, bool value) : Leaf(std::move(blackboard)), key(std::move(key)), value(value) {}
  std::string key;
  bool value;

  Status update() override { return blackboard->getBool(key) == value ? Status::Success : Status::Failure; }
};

// int が limit より小さければ Success
struct IsLess : BrainTree::Leaf {
  IsLess(BrainTree::Blackboard::Ptr blackboard, std::string key, int limit) : Leaf(std::move(blackboard)), key(std::move(key)), limit(limit) {}
  std::string key;
  int limit;

  Status update() override { return blackboard->getInt(key) < limit ? Status::Success : Status::Failure; }
};

// 文字列が value と等しければ Success
struct IsString : BrainTree::Leaf {
  IsString(BrainTree::Blackboard::Ptr blackboard, std::string key, std::string value) : Leaf(std::move(blackboard)), key(std::move(key)), value(std::move(value)) {}
  std::string key;
  std::string value;

  Status update() override { return blackboard->getString(key) == value ? Status::Success : Status::Failure; }
};

// 2つの文字列が等しければ Success
struct IsSameString : BrainTree::Leaf {
  IsSameString(BrainTree::Blackboard::Ptr blackboard, std::string key, std::string other)
      : Leaf(std::move(blackboard)), key(std::move(key)), other(std::move(other)) {}
  std::string key;
  std::string other;

  Status update() override { return blackboard->getString(key) == blackboard->getString(other) ? Status::Success : Status::Failure; }
};

struct SetBool : BrainTree::Leaf {
  SetBool(BrainTree::Blackboard::Ptr blackboard, std::string key, bool value) : Leaf(std::move(blackboard)), key(std::move(key)), value(value) {}
  std::string key;
  bool value;

  Status update() override {
    blackboard->setBool(key, value);
    return Status::Success;
  }
};

// 文字列 key に、文字列 source の値を書く
struct CopyString : BrainTree::Leaf {
  CopyString(BrainTree::Blackboard::Ptr blackboard, std::string key, std::string source)
      : Leaf(std::move(blackboard)), key(std::move(key)), source(std::move(source)) {}
  std::string key;
  std::string source;

  Status update() override {
    blackboard->setString(key, blackboard->getString(source));
    return Status::Success;
  }
};

struct SetInt : BrainTree::Leaf {
  SetInt(BrainTree::Blackboard::Ptr blackboard, std::string key, int value) : Leaf(std::move(blackboard)), key(std::move(key)), value(value) {}
  std::string key;
  int value;

  Status update() override {
    blackboard->setInt(key, value);
    return Status::Success;
  }
};

}  // namespace brain_tree_engine::robot
