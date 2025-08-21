"""
DyGraph: A dynamic, hot-reload build system for C++
"""

try:
    # Import the C++ class from the internal '_core' module
    from ._core import DyGraph
except ImportError as e:
    raise ImportError(
        "Failed to import the DyGraph C++ core. "
        "Please ensure the project is built correctly."
    ) from e

__all__ = ["DyGraph"]