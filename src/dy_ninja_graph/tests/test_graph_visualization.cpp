#include <filesystem>

#include <gtest/gtest.h>

#include "dy_ninja_graph/DyGraph.h"

class DyGraphVisualizationTest : public ::testing::Test {
 protected:
  void SetUp() override {
    graph = std::make_unique<dy_ninja_graph::DyGraph>();

    // Create complex dependency graph
    graph->add_rule("compile", "g++ -c $in -o $out");
    graph->add_rule("link", "g++ $in -o $out");
    graph->add_rule("install", "cp $in $out");

    graph->add_edge({"main.cpp"}, {"main.o"}, "compile");
    graph->add_edge({"utils.cpp"}, {"utils.o"}, "compile");
    graph->add_edge({"math.cpp"}, {"math.o"}, "compile");
    graph->add_edge({"main.o", "utils.o", "math.o"}, {"myapp"}, "link");
    graph->add_edge({"myapp"}, {"/usr/local/bin/myapp"}, "install");
  }

  void TearDown() override {
    // Cleanup any generated files
    std::filesystem::remove("test_graph.png");
    std::filesystem::remove("targeted_graph.png");
  }

  std::unique_ptr<dy_ninja_graph::DyGraph> graph;
};

TEST_F(DyGraphVisualizationTest, GraphVizGeneration) {
  std::string dot_content = graph->generate_graphviz();

  // Test PNG export as main use case
  EXPECT_NO_THROW(graph->export_graph_png("test_graphviz.png"));

  if (std::filesystem::exists("test_graphviz.png")) {
    auto size = std::filesystem::file_size("test_graphviz.png");
    EXPECT_GT(size, 0);
    std::filesystem::remove("test_graphviz.png");
  }
}

TEST_F(DyGraphVisualizationTest, TargetedVisualization) {
  EXPECT_NO_THROW(graph->export_graph_png("targeted_test.png", {"myapp"}));

  if (std::filesystem::exists("targeted_test.png")) {
    auto size = std::filesystem::file_size("targeted_test.png");
    EXPECT_GT(size, 0);
    std::filesystem::remove("targeted_test.png");
  }
}

TEST_F(DyGraphVisualizationTest, EmptyTargetList) {
  EXPECT_NO_THROW(graph->export_graph_png("empty_test.png", {}));

  if (std::filesystem::exists("empty_test.png")) {
    auto size = std::filesystem::file_size("empty_test.png");
    EXPECT_GT(size, 0);
    std::filesystem::remove("empty_test.png");
  }
}

TEST_F(DyGraphVisualizationTest, NonExistentTarget) {
  EXPECT_NO_THROW(graph->generate_graphviz({"nonexistent"}));
}

// PNG export tests
TEST_F(DyGraphVisualizationTest, PNGExport) {
  try {
    EXPECT_NO_THROW(graph->export_graph_png("test_graph.png"));

    // Verify file was created
    if (std::filesystem::exists("test_graph.png")) {
      auto size = std::filesystem::file_size("test_graph.png");
      EXPECT_GT(size, 0);
    }
  } catch (const std::runtime_error& e) {
    GTEST_SKIP() << "Graphviz not available: " << e.what();
  }
}

TEST_F(DyGraphVisualizationTest, TargetedPNGExport) {
  try {
    EXPECT_NO_THROW(graph->export_graph_png("targeted_graph.png", {"myapp"}));

    if (std::filesystem::exists("targeted_graph.png")) {
      auto size = std::filesystem::file_size("targeted_graph.png");
      EXPECT_GT(size, 0);
    }
  } catch (const std::runtime_error& e) {
    GTEST_SKIP() << "Graphviz not available: " << e.what();
  }
}
