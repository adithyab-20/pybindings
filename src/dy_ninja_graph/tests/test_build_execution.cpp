#include <filesystem>
#include <fstream>

#include <gtest/gtest.h>

#include "dy_ninja_graph/DyGraph.h"

class DyGraphBuildTest : public ::testing::Test {
 protected:
  void SetUp() override {
    graph = std::make_unique<dy_ninja_graph::DyGraph>();

    // Create test input file
    std::ofstream file("test_input.txt");
    file << "Hello from DyGraph!" << std::endl;
  }

  void TearDown() override {
    // Cleanup test files
    std::filesystem::remove("test_input.txt");
    std::filesystem::remove("test_output.txt");
    std::filesystem::remove(".ninja_log");
    std::filesystem::remove(".ninja_deps");
  }

  std::unique_ptr<dy_ninja_graph::DyGraph> graph;
};

TEST_F(DyGraphBuildTest, BuildExecution) {
  graph->add_rule("copy", "cp test_input.txt test_output.txt");
  graph->add_edge({"test_input.txt"}, {"test_output.txt"}, "copy");

  // Verify dependencies are correct
  auto deps = graph->get_dependencies("test_output.txt");
  ASSERT_EQ(deps.size(), 1);
  EXPECT_EQ(deps[0], "test_input.txt");

  // Execute build
  EXPECT_NO_THROW(graph->build("test_output.txt"));

  // Verify output file was created
  ASSERT_TRUE(std::filesystem::exists("test_output.txt"));

  // Verify content
  std::ifstream result("test_output.txt");
  std::string content;
  std::getline(result, content);
  EXPECT_EQ(content, "Hello from DyGraph!");
}

TEST_F(DyGraphBuildTest, IncrementalBuild) {
  graph->add_rule("copy", "cp test_input.txt test_output.txt");
  graph->add_edge({"test_input.txt"}, {"test_output.txt"}, "copy");

  // First build
  EXPECT_NO_THROW(graph->build("test_output.txt"));
  ASSERT_TRUE(std::filesystem::exists("test_output.txt"));

  // Second build should be up-to-date
  EXPECT_NO_THROW(graph->build("test_output.txt"));
}

TEST_F(DyGraphBuildTest, NonExistentTarget) {
  graph->add_rule("copy", "cp test_input.txt test_output.txt");

  // Should throw when building non-existent target
  EXPECT_THROW(graph->build("nonexistent.txt"), std::runtime_error);
}

TEST_F(DyGraphBuildTest, DependencyChain) {
  graph->add_rule("copy", "cp test_input.txt intermediate.txt");
  graph->add_rule("transform", "echo 'transformed' > final.txt");

  graph->add_edge({"test_input.txt"}, {"intermediate.txt"}, "copy");
  graph->add_edge({"intermediate.txt"}, {"final.txt"}, "transform");

  EXPECT_NO_THROW(graph->build("final.txt"));
  EXPECT_TRUE(std::filesystem::exists("final.txt"));

  // Cleanup additional files
  std::filesystem::remove("intermediate.txt");
  std::filesystem::remove("final.txt");
}
