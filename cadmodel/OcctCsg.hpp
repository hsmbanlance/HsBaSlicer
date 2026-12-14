/** @file OcctCsg.hpp
 * @brief Build OpenCascade B-Rep shapes from OCCT DRAW Test Harness scripts (text CSG).
 * @author HsBa
 */
#pragma once
#ifndef HSBA_SLICER_OCCTCSG_HPP
#define HSBA_SLICER_OCCTCSG_HPP

#include <cstddef>
#include <string_view>

#include <TopoDS_Shape.hxx>

namespace HsBa::Slicer
{
/// DRAW variable ShapeFromCsgScript reads back when the caller does not name one.
inline constexpr std::string_view kCsgDefaultShapeName = "result";

/**
 * @brief Evaluate an OCCT DRAW script in a worker process and return its resulting shape.
 *
 * The script is plain DRAW Test Harness text: one command per line, Tcl `set`/`expr`
 * available. The registered geometry vocabulary is the one a CSG description needs -
 * primitives (box, wedge, pcylinder, pcone, psphere, ptorus), transforms (ttranslate,
 * trotate, tscale, ...), bank utilities (compound, explode, orientation, nbshapes,
 * checkshape, vprops) and the boolean operations `bcut`/`bfuse`/`bcommon`/`bsection`. The
 * shape produced by the last command naming @p shapeName is what is returned; boolean
 * commands wrap their result in a compound, so callers needing a single solid have to
 * explore for a `TopAbs_SOLID` child (or run `explode` in the script).
 *
 * A script runs in a short-lived worker process with a full Tcl interpreter: the DRAW command
 * groups chosen here only limit the geometry vocabulary, not the language. Tcl registers `exec`,
 * `open`, `source`, `file` and friends when the interpreter is created, and
 * `readbrep`/`binsave`/`binrestore` are available as well, so a script is equivalent to a local
 * shell session and must come from a trusted source. The viewer and the STEP/IGES/mesh exchanges
 * behind `restore` and `saveas` are not registered.
 *
 * Each call gets a fresh interpreter, so neither shapes nor Tcl variables persist between calls.
 * The worker contains Tcl exits and native crashes, but is not an OS sandbox and inherits the
 * caller's filesystem and process permissions.
 *
 * @param script DRAW commands, lines separated by '\\n'; must not contain a NUL byte.
 * @param shapeName DRAW variable to read back; empty selects kCsgDefaultShapeName.
 * @return The resulting shape.
 * @throws InvalidArgumentError If the script is invalid or either argument holds a NUL byte.
 * @throws NotFoundError If the script leaves no shape under @p shapeName.
 * @throws RuntimeError If the worker exits abnormally or exceeds its 600-second limit.
 * @throws NotSupportedError If the build has no DRAW Test Harness (opencascade[tcl]), or a
 *         command group of it failed to register.
 */
TopoDS_Shape ShapeFromCsgScript(std::string_view script, std::string_view shapeName = {});

/**
 * @brief Number of shapes currently held by the host process DRAW bank.
 *
 * Text CSG evaluations happen in workers, so they do not populate the host process bank. Zero
 * when the build has no DRAW Test Harness.
 */
std::size_t CsgBankExtent();

/**
 * @brief Report whether this build can evaluate CSG scripts.
 *
 * False when the bridge was not compiled in: either OpenCASCADE has no Draw module, or the build
 * resolved HSBA_ENABLE_TEXT_CSG to OFF (which is what AUTO does for a REST server build, and which
 * holds even when the package does provide DRAW). ShapeFromCsgScript throws NotSupportedError
 * whenever this is false. A build that must ship the feature names HSBA_ENABLE_TEXT_CSG=ON and
 * keeps HSBA_REQUIRE_TEXT_CSG=ON, which fails the CMake configuration if DRAW is missing instead of
 * letting this flag quietly turn false.
 */
constexpr bool HasCsgSupport()
{
#ifdef USE_OCCT_DRAW
    return true;
#else
    return false;
#endif
}
}  // namespace HsBa::Slicer

#endif  // HSBA_SLICER_OCCTCSG_HPP
