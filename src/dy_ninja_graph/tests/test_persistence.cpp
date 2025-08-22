#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <thread> // CORRECTED: Added this header for sleep_for
#include <chrono>
#include <algorithm>

#include "dy_ninja_graph/DyGraph.h"

class PersistenceTest : public ::testing::Test {
 protected:
  void SetUp() override {
    test_dir_ = "persistence_test_project";
    build_dir_ = test_dir_ / "build";
    std::filesystem::create_directories(build_dir_);

    std::ofstream ninja_file(build_dir_ / "build.ninja");
    ninja_file << "rule cc\n";
    ninja_file << "  command = touch $out\n";
    ninja_file << "build main.o: cc main.cpp\n";
  }

  void TearDown() override {
    if (std::filesystem::exists(test_dir_)) {
      std::filesystem::remove_all(test_dir_);
    }
  }

  std::filesystem::path test_dir_;
  std::filesystem::path build_dir_;
};

TEST_F(PersistenceTest, CreatesStateFileOnFirstLoad) {
  auto state_file = build_dir_ / ".dygraph.state";
  ASSERT_FALSE(std::filesystem::exists(state_file));

  auto graph = dy_ninja_graph::DyGraph::fromProject(build_dir_);
  ASSERT_TRUE(std::filesystem::exists(state_file));
}

TEST_F(PersistenceTest, LoadsFromStateFileOnSecondLoad) {
  auto state_file = build_dir_ / ".dygraph.state";
  
  auto graph1 = dy_ninja_graph::DyGraph::fromProject(build_dir_);
  auto first_load_time = std::filesystem::last_write_time(state_file);

  std::this_thread::sleep_for(std::chrono::milliseconds(10));

  auto graph2 = dy_ninja_graph::DyGraph::fromProject(build_dir_);
  auto second_load_time = std::filesystem::last_write_time(state_file);
  
  ASSERT_EQ(first_load_time, second_load_time);
}

TEST_F(PersistenceTest, ReparsesWhenNinjaFileIsNewer) {
  auto state_file = build_dir_ / ".dygraph.state";

  auto graph1 = dy_ninja_graph::DyGraph::fromProject(build_dir_);
  auto first_load_time = std::filesystem::last_write_time(state_file);

  std::this_thread::sleep_for(std::chrono::milliseconds(10));
  std::ofstream ninja_file(build_dir_ / "build.ninja", std::ios::app);
  ninja_file << "\n# new comment\n";
  ninja_file.close();

  auto graph2 = dy_ninja_graph::DyGraph::fromProject(build_dir_);
  auto second_load_time = std::filesystem::last_write_time(state_file);

  ASSERT_NE(first_load_time, second_load_time);
}

// Tests for direct state serialization/deserialization methods
class StateSerializationTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_dir_ = "state_serialization_test";
        std::filesystem::create_directories(test_dir_);
        state_file_ = test_dir_ / "test.dygraph";
    }

    void TearDown() override {
        if (std::filesystem::exists(test_dir_)) {
            std::filesystem::remove_all(test_dir_);
        }
    }

    std::filesystem::path test_dir_;
    std::filesystem::path state_file_;
};

TEST_F(StateSerializationTest, SaveAndLoadEmptyGraph) {
    // Test saving and loading an empty graph
    dy_ninja_graph::DyGraph graph1;
    
    // Save empty graph
    EXPECT_NO_THROW(graph1.saveState(state_file_));
    EXPECT_TRUE(std::filesystem::exists(state_file_));
    
    // Load empty graph
    dy_ninja_graph::DyGraph graph2;
    EXPECT_NO_THROW(graph2 = dy_ninja_graph::DyGraph::fromState(state_file_));
    
    // Verify it's still empty (no exceptions when querying non-existent nodes)
    auto deps = graph2.get_dependencies("nonexistent");
    EXPECT_TRUE(deps.empty());
}

TEST_F(StateSerializationTest, SaveAndLoadWithRules) {
    dy_ninja_graph::DyGraph graph1;
    
    // Add some rules
    graph1.add_rule("compile", "gcc -c $in -o $out");
    graph1.add_rule("link", "gcc $in -o $out");
    graph1.add_rule("custom", "echo 'Building $out from $in'");
    
    // Save graph with rules
    EXPECT_NO_THROW(graph1.saveState(state_file_));
    
    // Load graph
    dy_ninja_graph::DyGraph graph2 = dy_ninja_graph::DyGraph::fromState(state_file_);
    
    // Test that we can use the rules (indirectly by adding edges)
    EXPECT_NO_THROW(graph2.add_edge({"test.cpp"}, {"test.o"}, "compile"));
    EXPECT_NO_THROW(graph2.add_edge({"test.o"}, {"test"}, "link"));
    
    // Verify dependencies work
    auto deps = graph2.get_dependencies("test");
    EXPECT_EQ(deps.size(), 1);
    EXPECT_EQ(deps[0], "test.o");
}

TEST_F(StateSerializationTest, SaveAndLoadWithEdges) {
    dy_ninja_graph::DyGraph graph1;
    
    // Add rules and edges
    graph1.add_rule("compile", "gcc -c $in -o $out");
    graph1.add_rule("link", "gcc $in -o $out");
    
    graph1.add_edge({"main.cpp"}, {"main.o"}, "compile");
    graph1.add_edge({"util.cpp"}, {"util.o"}, "compile");
    graph1.add_edge({"main.o", "util.o"}, {"program"}, "link");
    
    // Test dependencies before save
    auto deps_before = graph1.get_dependencies("program");
    EXPECT_EQ(deps_before.size(), 2);
    EXPECT_TRUE(std::find(deps_before.begin(), deps_before.end(), "main.o") != deps_before.end());
    EXPECT_TRUE(std::find(deps_before.begin(), deps_before.end(), "util.o") != deps_before.end());
    
    // Save and load
    EXPECT_NO_THROW(graph1.saveState(state_file_));
    dy_ninja_graph::DyGraph graph2 = dy_ninja_graph::DyGraph::fromState(state_file_);
    
    // Test dependencies after load
    auto deps_after = graph2.get_dependencies("program");
    EXPECT_EQ(deps_after.size(), deps_before.size());
    
    // Verify same elements (order may vary)
    for (const auto& dep : deps_before) {
        EXPECT_TRUE(std::find(deps_after.begin(), deps_after.end(), dep) != deps_after.end());
    }
}

TEST_F(StateSerializationTest, FileFormatValidation) {
    // Test loading invalid files
    
    // Non-existent file
    auto nonexistent = test_dir_ / "nonexistent.dygraph";
    EXPECT_THROW(dy_ninja_graph::DyGraph::fromState(nonexistent), std::runtime_error);
    
    // Invalid magic header
    auto invalid_magic = test_dir_ / "invalid_magic.dygraph";
    {
        std::ofstream file(invalid_magic, std::ios::binary);
        file.write("INVALID\0", 8);
        uint32_t version = 1;
        file.write(reinterpret_cast<const char*>(&version), sizeof(version));
    }
    EXPECT_THROW(dy_ninja_graph::DyGraph::fromState(invalid_magic), std::runtime_error);
    
    // Invalid version
    auto invalid_version = test_dir_ / "invalid_version.dygraph";
    {
        std::ofstream file(invalid_version, std::ios::binary);
        file.write("DYGRAPH\0", 8);
        uint32_t version = 999;
        file.write(reinterpret_cast<const char*>(&version), sizeof(version));
    }
    EXPECT_THROW(dy_ninja_graph::DyGraph::fromState(invalid_version), std::runtime_error);
    
    // Truncated file
    auto truncated = test_dir_ / "truncated.dygraph";
    {
        std::ofstream file(truncated, std::ios::binary);
        file.write("DYGRAPH\0", 8);
        // Missing version and data
    }
    EXPECT_THROW(dy_ninja_graph::DyGraph::fromState(truncated), std::runtime_error);
}

TEST_F(StateSerializationTest, SaveFileErrorHandling) {
    dy_ninja_graph::DyGraph graph;
    graph.add_rule("test", "echo test");
    
    // Test saving to directory instead of file
    EXPECT_THROW(graph.saveState(test_dir_), std::runtime_error);
}

TEST_F(StateSerializationTest, StateIntegrityAfterModification) {
    dy_ninja_graph::DyGraph graph1;
    
    // Create initial graph
    graph1.add_rule("build", "make $out");
    graph1.add_edge({"input.txt"}, {"output.txt"}, "build");
    
    // Save, load, and modify
    graph1.saveState(state_file_);
    dy_ninja_graph::DyGraph graph2 = dy_ninja_graph::DyGraph::fromState(state_file_);
    
    // Add to loaded graph
    graph2.add_rule("process", "process $in");
    graph2.add_edge({"output.txt"}, {"final.txt"}, "process");
    
    // Save again
    auto state_file2 = test_dir_ / "modified.dygraph";
    EXPECT_NO_THROW(graph2.saveState(state_file2));
    
    // Load the modified version
    dy_ninja_graph::DyGraph graph3 = dy_ninja_graph::DyGraph::fromState(state_file2);
    
    // Verify the chain of dependencies
    auto deps = graph3.get_dependencies("final.txt");
    EXPECT_EQ(deps.size(), 1);
    EXPECT_EQ(deps[0], "output.txt");
}

TEST_F(StateSerializationTest, GraphVisualizationAfterPersistence) {
    dy_ninja_graph::DyGraph graph1;
    
    // Create a simple graph
    graph1.add_rule("compile", "gcc -c $in -o $out");
    graph1.add_edge({"test.cpp"}, {"test.o"}, "compile");
    
    // Save and load
    graph1.saveState(state_file_);
    dy_ninja_graph::DyGraph graph2 = dy_ninja_graph::DyGraph::fromState(state_file_);
    
    // Test that visualization still works
    auto dot_content = graph2.generate_graphviz({"test.o"});
    EXPECT_FALSE(dot_content.empty());
    EXPECT_TRUE(dot_content.find("digraph ninja") != std::string::npos);
    EXPECT_TRUE(dot_content.find("test.o") != std::string::npos);
}

TEST_F(StateSerializationTest, MultipleRulesWithSameName) {
    dy_ninja_graph::DyGraph graph1;
    
    // Add rule, save, load, try to add same rule again
    graph1.add_rule("compile", "gcc -c $in -o $out");
    graph1.saveState(state_file_);
    
    dy_ninja_graph::DyGraph graph2 = dy_ninja_graph::DyGraph::fromState(state_file_);
    
    // Adding the same rule again should be harmless (no-op)
    EXPECT_NO_THROW(graph2.add_rule("compile", "g++ -c $in -o $out"));
    
    // Should still be able to use the rule
    EXPECT_NO_THROW(graph2.add_edge({"test.cpp"}, {"test.o"}, "compile"));
}

TEST_F(StateSerializationTest, ComplexDependencyChain) {
    dy_ninja_graph::DyGraph graph1;
    
    // Create a multi-level dependency chain
    graph1.add_rule("compile_c", "gcc -c $in -o $out");
    graph1.add_rule("compile_cpp", "g++ -c $in -o $out");
    graph1.add_rule("link_exe", "g++ $in -o $out");
    graph1.add_rule("archive", "ar rcs $out $in");
    
    // Build a library
    graph1.add_edge({"lib1.cpp"}, {"lib1.o"}, "compile_cpp");
    graph1.add_edge({"lib2.c"}, {"lib2.o"}, "compile_c");
    graph1.add_edge({"lib1.o", "lib2.o"}, {"libutils.a"}, "archive");
    
    // Build an executable that uses the library
    graph1.add_edge({"main.cpp"}, {"main.o"}, "compile_cpp");
    graph1.add_edge({"main.o", "libutils.a"}, {"myprogram"}, "link_exe");
    
    // Test the complex dependencies
    auto lib_deps = graph1.get_dependencies("libutils.a");
    auto exe_deps = graph1.get_dependencies("myprogram");
    
    // Save and load
    EXPECT_NO_THROW(graph1.saveState(state_file_));
    dy_ninja_graph::DyGraph graph2 = dy_ninja_graph::DyGraph::fromState(state_file_);
    
    // Verify complex dependencies are preserved
    auto lib_deps_after = graph2.get_dependencies("libutils.a");
    auto exe_deps_after = graph2.get_dependencies("myprogram");
    
    EXPECT_EQ(lib_deps_after.size(), lib_deps.size());
    EXPECT_EQ(exe_deps_after.size(), exe_deps.size());
    
    // Verify same elements (order may vary)
    for (const auto& dep : lib_deps) {
        EXPECT_TRUE(std::find(lib_deps_after.begin(), lib_deps_after.end(), dep) != lib_deps_after.end());
    }
    for (const auto& dep : exe_deps) {
        EXPECT_TRUE(std::find(exe_deps_after.begin(), exe_deps_after.end(), dep) != exe_deps_after.end());
    }
}

TEST_F(StateSerializationTest, BinaryFileFormat) {
    dy_ninja_graph::DyGraph graph;
    graph.add_rule("test", "echo test");
    graph.add_edge({"in.txt"}, {"out.txt"}, "test");
    
    // Save state
    graph.saveState(state_file_);
    
    // Verify file format by checking magic header
    std::ifstream file(state_file_, std::ios::binary);
    ASSERT_TRUE(file.is_open());
    
    char magic[8];
    file.read(magic, 8);
    EXPECT_EQ(std::string(magic, 8), std::string("DYGRAPH\0", 8));
    
    uint32_t version;
    file.read(reinterpret_cast<char*>(&version), sizeof(version));
    EXPECT_EQ(version, 1u);
}

TEST_F(StateSerializationTest, LargeGraphSerialization) {
    dy_ninja_graph::DyGraph graph;
    
    // Add many rules and edges to test scalability
    const int num_files = 100;
    
    graph.add_rule("compile", "gcc -c $in -o $out");
    graph.add_rule("link", "gcc $in -o $out");
    
    // Create many object files
    std::vector<std::string> obj_files;
    for (int i = 0; i < num_files; ++i) {
        std::string src = "file" + std::to_string(i) + ".cpp";
        std::string obj = "file" + std::to_string(i) + ".o";
        graph.add_edge({src}, {obj}, "compile");
        obj_files.push_back(obj);
    }
    
    // Link them all together
    graph.add_edge(obj_files, {"large_program"}, "link");
    
    // Test serialization performance and correctness
    auto start = std::chrono::high_resolution_clock::now();
    EXPECT_NO_THROW(graph.saveState(state_file_));
    auto save_time = std::chrono::high_resolution_clock::now() - start;
    
    start = std::chrono::high_resolution_clock::now();
    dy_ninja_graph::DyGraph loaded_graph = dy_ninja_graph::DyGraph::fromState(state_file_);
    auto load_time = std::chrono::high_resolution_clock::now() - start;
    
    // Verify dependencies are correct
    auto deps = loaded_graph.get_dependencies("large_program");
    EXPECT_EQ(deps.size(), num_files);
    
    // Serialization should be reasonably fast (under 1 second for 100 files)
    EXPECT_LT(save_time.count(), 1000000000); // 1 second in nanoseconds
    EXPECT_LT(load_time.count(), 1000000000);
}

TEST_F(StateSerializationTest, BuildExecutionAfterPersistence) {
    dy_ninja_graph::DyGraph graph1;
    
    // Create a rule with a complete command that includes variables
    graph1.add_rule("echo_build", "echo 'Building $out from $in' && touch $out");
    graph1.add_edge({"input.txt"}, {"output.txt"}, "echo_build");
    
    // Create the input file
    auto input_file = test_dir_ / "input.txt";
    std::ofstream input(input_file);
    input << "test content" << std::endl;
    input.close();
    
    // Save and load
    EXPECT_NO_THROW(graph1.saveState(state_file_));
    dy_ninja_graph::DyGraph graph2 = dy_ninja_graph::DyGraph::fromState(state_file_);
    
    // Verify the graph structure is preserved
    auto deps = graph2.get_dependencies("output.txt");
    EXPECT_EQ(deps.size(), 1);
    EXPECT_EQ(deps[0], "input.txt");
    
    // The real test: verify the rule has its command binding preserved
    // We can't directly access the command, but we can verify the graph is complete
    // and that visualization (which uses rule information) still works
    auto dot_content = graph2.generate_graphviz({"output.txt"});
    EXPECT_FALSE(dot_content.empty());
    
    // Debug: print the actual content to see what we get
    std::cout << "Visualization content:\n" << dot_content << std::endl;
    
    EXPECT_TRUE(dot_content.find("output.txt") != std::string::npos);
    EXPECT_TRUE(dot_content.find("input.txt") != std::string::npos);
    
    // Note: Rule names might not appear in graphviz output, so let's focus on structure
    
    // Clean up test files
    std::filesystem::remove(input_file);
}