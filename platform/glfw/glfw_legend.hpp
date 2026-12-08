#pragma once

#include <string>

struct GLFWwindow;

// A legend over the bottom-left corner of the window, one line per entry: the keys a demo answers to. Empty text hides
// it. macOS only (a child window, as GLFW's view hosts the renderer's layer and takes no subviews); elsewhere it does
// nothing.
#if defined(__APPLE__)
void setGLFWLegend(GLFWwindow *window, const std::string &text);
#else
inline void setGLFWLegend(GLFWwindow *, const std::string &) {}
#endif
