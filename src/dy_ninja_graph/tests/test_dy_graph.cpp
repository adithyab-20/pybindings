#include <filesystem>
#include <fstream>

#include <gtest/gtest.h>

#include "dy_ninja_graph/DyGraph.h"

using namespace dy_ninja_graph;

// Test fixture for DyGraph with setup/cleanup
class DyGraphTest : public ::testing::Test {
 protected:
  void SetUp() override {
    // Create test input file
    std::ofstream file("test_input.txt");
    file << "Hello, World!" << std::endl;
    file.close();

    // Ensure clean state
    cleanup_files();
  }

  void TearDown() override { cleanup_files(); }

 private:
  void cleanup_files() {
    // Clean up test files
    std::filesystem::remove("test_input.txt");
    std::filesystem::remove("test_output.txt");
    std::filesystem::remove("main.o");
    std::filesystem::remove("utils.o");
    std::filesystem::remove("myapp");
    std::filesystem::remove(".ninja_log");
    std::filesystem::remove(".ninja_deps");
  }
};

// Core API Tests

TEST_F(DyGraphTest, Construction) {
  DyGraph graph;
  SUCCEED();
}

TEST_F(DyGraphTest, RuleManagement) {
  DyGraph graph;

  EXPECT_NO_THROW(graph.add_rule("copy", "cp $in $out"));
  EXPECT_THROW(graph.add_rule("copy", "different command"), std::runtime_error);
}

TEST_F(DyGraphTest, EdgeCreation) {
  DyGraph graph;

  graph.add_rule("copy", "cp $in $out");
  graph.add_edge({"input.txt"}, {"output.txt"}, "copy");

  auto deps = graph.get_dependencies("output.txt");
  EXPECT_EQ(deps.size(), 1);
  EXPECT_EQ(deps[0], "input.txt");
}

TEST_F(DyGraphTest, MultiInputsOutputs) {
  DyGraph graph;

  graph.add_rule("link", "ld $in -o $out");
  graph.add_edge({"file1.o", "file2.o"}, {"executable"}, "link");

  auto deps = graph.get_dependencies("executable");
  EXPECT_EQ(deps.size(), 2);
}

// State Management Tests

TEST_F(DyGraphTest, ClearOperation) {
  DyGraph graph;
  graph.add_rule("copy", "cp $in $out");

  // Add some edges
  graph.add_edge({"file1.txt"}, {"file1.out"}, "copy");

  // Clear should reset build flags (pile-up strategy)
  EXPECT_NO_THROW(graph.clear());

  // Should be able to add new edges after clear
  EXPECT_NO_THROW(graph.add_edge({"file2.txt"}, {"file2.out"}, "copy"));
}

TEST_F(DyGraphTest, ResetOperation) {
  DyGraph graph;
  graph.add_rule("copy", "cp $in $out");
  graph.add_edge({"file1.txt"}, {"file1.out"}, "copy");

  // Reset should provide clean slate
  EXPECT_NO_THROW(graph.reset());

  // After reset, rules should be gone
  EXPECT_THROW(graph.add_edge({"file2.txt"}, {"file2.out"}, "copy"),
               std::runtime_error);

  // Need to re-add rule
  graph.add_rule("copy", "cp $in $out");
  EXPECT_NO_THROW(graph.add_edge({"file2.txt"}, {"file2.out"}, "copy"));
}

// Build Integration Tests

TEST_F(DyGraphTest, Build) {
  // Create input file first
  {
    std::ofstream file("test_input.txt");
    file << "Hello from DyGraph!" << std::endl;
  }

  DyGraph graph;

  // Add copy rule (should work on most systems)
  graph.add_rule("copy", "cp test_input.txt test_output.txt");
  graph.add_edge({"test_input.txt"}, {"test_output.txt"}, "copy");

  // Build should complete successfully
  EXPECT_NO_THROW(graph.build("test_output.txt"));

  // Output file should exist
  EXPECT_TRUE(std::filesystem::exists("test_output.txt"));
}

TEST_F(DyGraphTest, IncrementalBuild) {
  // Create input file first
  {
    std::ofstream file("test_input.txt");
    file << "Hello from DyGraph!" << std::endl;
  }

  DyGraph graph;

  graph.add_rule("copy", "cp test_input.txt test_output.txt");
  graph.add_edge({"test_input.txt"}, {"test_output.txt"}, "copy");

  // First build
  EXPECT_NO_THROW(graph.build("test_output.txt"));
  EXPECT_TRUE(std::filesystem::exists("test_output.txt"));

  // Second build should be up-to-date
  EXPECT_NO_THROW(graph.build("test_output.txt"));
}

// Error Handling Tests

TEST_F(DyGraphTest, ErrorHandling) {
  DyGraph graph;

  // Missing rule should throw
  EXPECT_THROW(graph.add_edge({"input.txt"}, {"output.txt"}, "nonexistent"),
               std::runtime_error);

  // Missing target should throw
  graph.add_rule("copy", "cp $in $out");
  EXPECT_THROW(graph.build("nonexistent_target"), std::runtime_error);
}

// Workflow Tests

TEST_F(DyGraphTest, DevelopmentWorkflow) {
  DyGraph graph;

  // Setup C++-like build
  graph.add_rule("compile", "echo 'Compiling $in' && cp $in $out");

  // Development iterations with pile-up
  for (int i = 0; i < 3; ++i) {
    graph.clear(); // Fast reset
    graph.add_edge({"test_input.txt"}, {"app_v" + std::to_string(i) + ".o"},
                   "compile");
  }

  // Should work fine with pile-up - just verify it doesn't crash
  EXPECT_NO_THROW(graph.get_dependencies("app_v2.o"));
}