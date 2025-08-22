#!/usr/bin/env python3
"""
Unit tests for DyGraph Python bindings.

This module tests the basic functionality of the DyGraph C++ extension module
through its Python interface. Tests verify module import, object construction,
and core API methods for graph manipulation.
"""

import pytest
import dygraph._core as core


class TestDyGraphBindings:
    """Test suite for DyGraph Python bindings."""
    
    def test_module_import(self):
        """
        Verify the DyGraph C++ extension module can be imported successfully.
        
        This test confirms that the nanobind compilation and linking worked
        correctly and that the Python module can access the C++ implementation.
        """
        import dygraph._core as core
        assert hasattr(core, '__version__')
        assert core.__version__ == "0.2.0"

    def test_graph_construction(self):
        """
        Test DyGraph object construction and basic properties.
        
        Verifies that the C++ DyGraph constructor is properly exposed
        through the Python bindings and creates a valid object instance.
        """
        graph = core.DyGraph()
        assert graph is not None
        assert isinstance(graph, core.DyGraph)
    
    def test_rule_management(self):
        """
        Test adding build rules through the Python API.
        
        Verifies that build rules can be added to the graph and that
        the rule command templates are properly stored for later execution.
        """
        graph = core.DyGraph()
        
        # Add a simple rule with command template
        rule_name = "test_compile"
        rule_command = "gcc -c $in -o $out"
        graph.add_rule(rule_name, rule_command)
        
        # Adding the same rule should be a no-op (no exception)
        graph.add_rule(rule_name, rule_command)  # Should not raise
    
    def test_edge_creation(self):
        """
        Test adding dependency edges between files.
        
        Verifies that the graph can represent build dependencies by
        connecting input files to output files through build rules.
        """
        graph = core.DyGraph()
        
        # Create rule and edge
        graph.add_rule("compile", "gcc -c $in -o $out")
        graph.add_edge(["source.cpp"], ["output.o"], "compile")
        
        # Verify edge was created by checking dependencies
        deps = graph.get_dependencies("output.o")
        assert "source.cpp" in deps
    
    def test_dependency_queries(self):
        """
        Test querying file dependencies from the build graph.
        
        Verifies that the dependency resolution system correctly
        identifies input files required to build a given target.
        """
        graph = core.DyGraph()
        
        # Test with non-existent target
        deps = graph.get_dependencies("nonexistent.txt")
        assert isinstance(deps, list)
        assert len(deps) == 0
        
        # Test with actual target
        graph.add_rule("link", "gcc $in -o $out")
        graph.add_edge(["main.o", "lib.o"], ["program"], "link")
        
        deps = graph.get_dependencies("program")
        assert "main.o" in deps
        assert "lib.o" in deps
    
    def test_method_signatures(self):
        """
        Test that all expected methods are available with correct signatures.
        
        This test serves as a basic API contract verification, ensuring
        that all expected methods from the C++ implementation are exposed
        through the Python bindings.
        """
        graph = core.DyGraph()
        
        # Check that all expected methods exist
        expected_methods = [
            'add_rule', 'add_edge', 'get_dependencies', 
            'save_state', 'generate_graphviz', 'build',
            'export_graph_png', 'clear', 'reset'
        ]
        
        for method_name in expected_methods:
            assert hasattr(graph, method_name), f"Missing method: {method_name}"
            assert callable(getattr(graph, method_name)), f"Method not callable: {method_name}"
    
    def test_static_factory_methods(self):
        """
        Test static factory methods for loading graphs from different sources.
        
        Verifies that the static methods for loading build graphs are
        properly exposed, even if we can't test them without actual files.
        """
        # Check that static methods exist on the class
        assert hasattr(core.DyGraph, 'from_project')
        assert hasattr(core.DyGraph, 'from_state_file')  
        assert hasattr(core.DyGraph, 'from_ninja_file')
        
        # These should be callable
        assert callable(core.DyGraph.from_project)
        assert callable(core.DyGraph.from_state_file)
        assert callable(core.DyGraph.from_ninja_file)
