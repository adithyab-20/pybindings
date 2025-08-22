#!/usr/bin/env python3
"""
Test script to verify DyGraph state persistence works correctly
"""

import tempfile
import os
import pytest
import dygraph._core as core

def test_persistence_cycle():
    """Test the complete save -> load cycle"""
    
    # Create a new graph and add some rules/edges
    graph1 = core.DyGraph()
    
    # Add a build rule with complex commands that include variables
    graph1.add_rule("compile", "gcc -c $in -o $out -MMD -MP -MF $out.d")
    graph1.add_rule("link", "gcc $in -o $out")
    graph1.add_rule("echo_build", "echo 'Building $out from $in' && touch $out")
    
    # Add some edges
    graph1.add_edge(["main.cpp"], ["main.o"], "compile")
    graph1.add_edge(["util.cpp"], ["util.o"], "compile") 
    graph1.add_edge(["main.o", "util.o"], ["program"], "link")
    
    # Test dependencies
    deps = graph1.get_dependencies("program")
    assert len(deps) == 2
    assert "main.o" in deps
    assert "util.o" in deps
    
    # Save state to temporary file
    with tempfile.NamedTemporaryFile(suffix='.dygraph', delete=False) as tmp:
        state_file = tmp.name
    
    graph1.save_state(state_file)
    
    # Load state from file
    graph2 = core.DyGraph.from_state_file(state_file)
    
    # Verify the loaded graph has the same structure
    deps2 = graph2.get_dependencies("program")
    assert deps == deps2, f"Dependencies mismatch: {deps} != {deps2}"
    
    # Critical test: Verify we can still add edges using the loaded rules
    # This proves the rule bindings (commands) were preserved
    graph2.add_edge(["config.cpp"], ["config.o"], "compile")  # Uses preserved 'compile' rule
    graph2.add_edge(["test.txt"], ["test.out"], "echo_build")   # Uses preserved 'echo_build' rule
    
    deps3 = graph2.get_dependencies("config.o")
    deps4 = graph2.get_dependencies("test.out")
    assert "config.cpp" in deps3
    assert "test.txt" in deps4
    
    # Test graph visualization still works (requires complete rule information)
    dot_content = graph2.generate_graphviz(["program"])
    assert len(dot_content) > 0
    assert "digraph ninja" in dot_content
    
    # Clean up
    os.unlink(state_file)

def test_invalid_file():
    """Test handling of invalid state files"""
    
    # Test non-existent file
    with pytest.raises(Exception):
        graph = core.DyGraph.from_state_file("/nonexistent/path/file.dygraph")
    
    # Test invalid file format
    with tempfile.NamedTemporaryFile(suffix='.dygraph', delete=False) as tmp:
        tmp.write(b"invalid file content")
        invalid_file = tmp.name
    
    with pytest.raises(Exception):
        graph = core.DyGraph.from_state_file(invalid_file)
    
    os.unlink(invalid_file)


def test_empty_graph_persistence():
    """Test persistence of an empty graph"""
    graph1 = core.DyGraph()
    
    with tempfile.NamedTemporaryFile(suffix='.dygraph', delete=False) as tmp:
        state_file = tmp.name
    
    # Save and load empty graph
    graph1.save_state(state_file)
    graph2 = core.DyGraph.from_state_file(state_file)
    
    # Should be able to query non-existent targets without error
    deps = graph2.get_dependencies("nonexistent")
    assert deps == []
    
    os.unlink(state_file)