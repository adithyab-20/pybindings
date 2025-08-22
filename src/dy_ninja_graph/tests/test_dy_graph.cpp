// src/dy_ninja_graph/tests/test_dy_graph.cpp
#include <cstdio> // For std::remove
#include <fstream>
#include <iostream>

#include <gtest/gtest.h>

#include "dy_ninja_graph/DyGraph.h"

using namespace dy_ninja_graph;

// Test fixture for DyGraph with setup/cleanup
class DyGraphTest : public ::testing::Test {
 protected:
  void SetUp() override {
    // Create test input file
    std::ofstream file("test_input.txt");
    file << "Hello, World!\n"; // Use '\n' instead of std::endl
    file.close();
  }

  void TearDown() override { cleanup_files(); }

 private:
  // Make static since it doesn't use member variables
  static void cleanup_files() {
    // Clean up test files - cast to void to silence cert-err33-c warnings
    static_cast<void>(std::remove("test_input.txt"));
    static_cast<void>(std::remove("test_output.txt"));
    static_cast<void>(std::remove("test_output2.txt"));
    static_cast<void>(std::remove("test_export.png"));
    static_cast<void>(std::remove("app_v0.o"));
    static_cast<void>(std::remove("app_v1.o"));
    static_cast<void>(std::remove("app_v2.o"));
  }
};

TEST_F(DyGraphTest, CanCreateGraph) {
  const DyGraph graph; // Make const since we're not modifying it
  // Test passes if no exception is thrown
}

TEST_F(DyGraphTest, CanAddRule) {
  DyGraph graph;
  graph.add_rule("copy", "cp $in $out");

  // Adding duplicate rule should be a no-op (no exception)
  EXPECT_NO_THROW(graph.add_rule("copy", "different command"));
}

TEST_F(DyGraphTest, CanAddEdge) {
  DyGraph graph;
  graph.add_rule("copy", "cp $in $out");
  graph.add_edge({"test_input.txt"}, {"test_output.txt"}, "copy");

  // Test passes if no exception is thrown
}

TEST_F(DyGraphTest, ThrowsOnUnknownRule) {
  DyGraph graph;
  EXPECT_THROW(
      graph.add_edge({"test_input.txt"}, {"test_output.txt"}, "unknown_rule"),
      std::runtime_error);
}

TEST_F(DyGraphTest, CanGetDependencies) {
  DyGraph graph;
  graph.add_rule("copy", "cp $in $out");
  graph.add_edge({"test_input.txt"}, {"test_output.txt"}, "copy");

  auto deps = graph.get_dependencies("test_output.txt");
  EXPECT_FALSE(deps.empty());
}

TEST_F(DyGraphTest, ReturnsEmptyForUnknownTarget) {
  const DyGraph graph;
  auto deps = graph.get_dependencies("nonexistent.txt");
  EXPECT_TRUE(deps.empty());
}

TEST_F(DyGraphTest, CanGenerateGraphviz) {
  DyGraph graph;
  graph.add_rule("copy", "cp $in $out");
  graph.add_edge({"test_input.txt"}, {"test_output.txt"}, "copy");

  std::string dot = graph.generate_graphviz();
  EXPECT_FALSE(dot.empty());
  EXPECT_NE(dot.find("digraph"), std::string::npos);
}

TEST_F(DyGraphTest, CanExportGraphPng) {
  DyGraph graph;
  graph.add_rule("copy", "cp $in $out");
  graph.add_edge({"test_input.txt"}, {"test_output.txt"}, "copy");

  // Test that export_graph_png can be called without throwing
  EXPECT_NO_THROW(graph.export_graph_png("test_export.png"));

  // Clean up
  static_cast<void>(std::remove("test_export.png"));
}

// Conditional compilation for build test
#ifdef ENABLE_SLOW_TESTS
TEST_F(DyGraphTest, CanBuildTarget) {
  DyGraph graph;

  // Create test files
  {
    std::ofstream file("test_input.txt");
    file << "Hello from DyGraph!\n"; // Use '\n' instead of std::endl
    file.close();
  }

  graph.add_rule("copy", "cp $in $out");
  graph.add_edge({"test_input.txt"}, {"test_output.txt"}, "copy");

  graph.build("test_output.txt");

  // Verify output file was created
  std::ifstream result("test_output.txt");
  EXPECT_TRUE(result.good());
}

TEST_F(DyGraphTest, CanCreateVisualization) {
  DyGraph graph;

  // Create test files
  {
    std::ofstream file("test_input.txt");
    file << "Hello from DyGraph!\n"; // Use '\n' instead of std::endl
    file.close();
  }

  graph.add_rule("copy", "cp $in $out");
  graph.add_edge({"test_input.txt"}, {"test_output.txt"}, "copy");

  // This test only checks if the method can be called without throwing
  EXPECT_NO_THROW(graph.visualize_graph("test_graph.png"));

  // Clean up
  static_cast<void>(std::remove("test_graph.png"));
}
#endif

TEST_F(DyGraphTest, CanHandleComplexDependencies) {
  DyGraph graph;

  graph.add_rule("compile", "gcc -c $in -o $out");
  graph.add_rule("link", "gcc $in -o $out");

  // Create chain of dependencies
  for (int counter = 0; counter < 3; ++counter) {
    graph.add_edge({"test_input.txt"},
                   {"app_v" + std::to_string(counter) + ".o"}, "compile");
  }

  // Test passes if no exception is thrown
}

TEST_F(DyGraphTest, CanMoveConstruct) {
  DyGraph graph1;
  graph1.add_rule("copy", "cp $in $out");
  graph1.add_edge({"test_input.txt"}, {"test_output.txt"}, "copy");

  // Move construct
  DyGraph graph2 = std::move(graph1);

  // Verify the moved graph works
  auto deps = graph2.get_dependencies("test_output.txt");
  EXPECT_FALSE(deps.empty());

  std::string dot = graph2.generate_graphviz();
  EXPECT_FALSE(dot.empty());
}

TEST_F(DyGraphTest, CanMoveAssign) {
  DyGraph graph1;
  graph1.add_rule("copy", "cp $in $out");
  graph1.add_edge({"test_input.txt"}, {"test_output.txt"}, "copy");

  DyGraph graph2;

  // Move assign
  graph2 = std::move(graph1);

  // Verify the moved graph works
  auto deps = graph2.get_dependencies("test_output.txt");
  EXPECT_FALSE(deps.empty());

  std::string dot = graph2.generate_graphviz();
  EXPECT_FALSE(dot.empty());
}

TEST_F(DyGraphTest, CanClearAndReset) {
  DyGraph graph;
  graph.add_rule("copy", "cp $in $out");
  graph.add_edge({"test_input.txt"}, {"test_output.txt"}, "copy");

  // Test clear and reset methods (should not throw)
  EXPECT_NO_THROW(graph.clear());
  EXPECT_NO_THROW(graph.reset());
}
