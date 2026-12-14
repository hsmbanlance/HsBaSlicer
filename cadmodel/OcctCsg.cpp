/** @file OcctCsg.cpp
 * @brief Implementation of the OCCT DRAW Test Harness bridge for text CSG scripts.
 * @author HsBa
 *
 * This translation unit is the only place in the project that includes Draw headers, so
 * the TKDraw/TKTopTest dependency stays out of the widely included OcctModel.hpp.
 */
#include "OcctCsg.hpp"
#include "OcctCsgWorker.hpp"

#include <string>

#include "base/error.hpp"

#ifdef USE_OCCT_DRAW

#include <mutex>

#include <BOPTest.hxx>
#include <BRepTest.hxx>
#include <DBRep.hxx>
#include <Draw.hxx>
#include <Draw_Interpretor.hxx>
#include <Standard_Failure.hxx>

namespace HsBa::Slicer
{
namespace
{
// DRAW keeps one interpreter per process (Draw::GetInterpretor() returns a file scope
// object of TKDraw), and every command group registers itself into it. Tcl interpreters
// are not reentrant, so script evaluation is serialised on this mutex.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables) guards the shared interpreter
std::mutex g_csgMutex;

// Tcl_Eval returns TCL_OK, but this file must not include <tcl.h>: TKDraw links Tcl
// privately, so depending on the Tcl header (or import library) here would leak a
// dependency the rest of the project neither sees nor satisfies.
constexpr int kTclOk = 0;

#ifdef HSBA_OCCT_STATIC_TCL
// A non-DRAWEXE binary that merely links OCCT's DRAW toolkits still destroys the file-scope
// global theCommands at exit, and ~Draw_Interpretor() calls Tcl_Exit(). DRAWEXE avoids the fault
// by starting Tcl from its own main via Tcl_FindExecutable; an embedded consumer has no such
// main, so that finalisation walks a never-started Tcl thread allocator and aborts the process
// after every test already passed - even when the CSG bridge itself is never called. Starting
// Tcl once at load makes the exit-time Tcl_Exit safe. Guarded by HSBA_OCCT_STATIC_TCL, which
// cadmodel's CMakeLists defines for static (non-shared) builds - Linux and macOS, per the root
// BUILD_SHARED_LIBS switch: the fault is specific to how a static link merges libtcl into every
// consumer (the same thing that makes Tcl_FindExecutable linkable there), and the default Windows
// dynamic build must stay excluded. Declared by hand so this TU still does not depend on <tcl.h>
// (see kTclOk above).
extern "C" void Tcl_FindExecutable(const char* argv0);

// Namespace-scope initialisation runs before main and before any exit handler, so it is
// order-independent with respect to ~theCommands (unlike an atexit/on_exit guard would be).
const bool g_tclRuntimeStarted = []
{
    Tcl_FindExecutable(nullptr);
    return true;
}();
#endif  // HSBA_OCCT_STATIC_TCL

/// One DRAW command group: a name for diagnostics plus its registration entry point.
struct CommandGroup
{
    const char* name;
    void (*add)(Draw_Interpretor&);
};

// The documented CSG vocabulary: primitives, transforms, bank utilities and booleans.
// BRepTest::AllCommands() would add twenty more groups (curves, surfaces, fillets, sweeps,
// viewer helpers); they stay out so the geometry vocabulary does not grow by accident. This
// is not a sandbox - Init() creates a full Tcl interpreter, whose core commands (exec, open,
// source, ...) are registered by Tcl itself and cannot be limited by choosing groups here.
constexpr CommandGroup g_commandGroups[] = {
    // compound, explode, orientation, nbshapes, check, readbrep/binsave/binrestore
    {.name = "DBRep::BasicCommands", .add = DBRep::BasicCommands},
    // box, wedge, pcylinder, pcone, psphere, ptorus
    {.name = "BRepTest::PrimitiveCommands", .add = BRepTest::PrimitiveCommands},
    // ttranslate, trotate, tscale, tmirror, tcopy, reset
    {.name = "BRepTest::BasicCommands", .add = BRepTest::BasicCommands},
    // lprops, sprops, vprops
    {.name = "BRepTest::GPropCommands", .add = BRepTest::GPropCommands},
    // checkshape, checksection, checkdiff, ...
    {.name = "BRepTest::CheckCommands", .add = BRepTest::CheckCommands},
    // bcut, bfuse, bcommon, bsection and the bop* family
    {.name = "BOPTest::BOPCommands", .add = BOPTest::BOPCommands},
};

std::string FailureText(const Standard_Failure& failure)
{
    // OCCT 8 documents what() as returning "" rather than a null pointer when no message was set.
    const char* const message = failure.what();
    return (message != nullptr && message[0] != '\0') ? message : "no message";
}

/// Register one DRAW command group; empty on success, otherwise the reason it failed.
std::string AddCommandGroup(const CommandGroup& group, Draw_Interpretor& interpretor)
{
    try
    {
        group.add(interpretor);
        return {};
    }
    catch (const Standard_Failure& failure)
    {
        return std::string("DRAW command group ") + group.name + " failed to register: " + FailureText(failure);
    }
}

/**
 * @brief Create the shared interpreter and register the command groups, once per process.
 * @return Empty on success, otherwise the reason why CSG scripts cannot be evaluated.
 *
 * The reason is returned instead of thrown for Standard_Failure and Tcl evaluation errors:
 * DRAW's registration functions flag themselves as done before they register anything,
 * so an exception escaping here would reset the interpreter on the next call (Init() deletes the
 * Tcl interpreter) while the groups silently skip re-registration - leaving an interpreter
 * with no commands and no trace of why. Fixing that would need a retry that cannot work,
 * therefore the first failure is turned into a permanent message.
 * @pre g_csgMutex is held.
 */
const std::string& InterpretorSetup()
{
    static const std::string problem = []
    {
        try
        {
            Draw_Interpretor& interpretor = Draw::GetInterpretor();
            // The default constructor does not create the Tcl interpreter, Init() does. Every
            // call resets it, which also drops previously registered commands - hence once only.
            interpretor.Init();
            for (const CommandGroup& group : g_commandGroups)
            {
                if (std::string reason = AddCommandGroup(group, interpretor); !reason.empty())
                {
                    return reason;
                }
            }
            // Same flag BRepTest::AllCommands sets: shapes are kept topologically, there is no
            // viewer to draw into.
            if (interpretor.Eval("set Draw_TOPOLOGY 1") != kTclOk)
            {
                const char* const message = interpretor.Result();
                return std::string("DRAW interpreter setup failed: ") +
                       (message != nullptr ? message : "no error message");
            }
            return std::string();
        }
        catch (const Standard_Failure& failure)
        {
            return std::string("DRAW interpreter setup failed: ") + FailureText(failure);
        }
    }();
    return problem;
}
}  // namespace

Detail::CsgEvaluationResult Detail::EvaluateCsgScriptInProcess(std::string_view script, std::string_view shapeName)
{
    if (script.empty())
    {
        return {{}, Detail::CsgEvaluationError::InvalidArgument, "Empty CSG script"};
    }
    if (script.find('\0') != std::string_view::npos || shapeName.find('\0') != std::string_view::npos)
    {
        // Eval() and DBRep::Get() take C strings, so an embedded NUL would silently truncate
        // the script (or the variable name) and hand back the geometry of a partial program.
        return {{}, Detail::CsgEvaluationError::InvalidArgument,
                "CSG script and shape name must not contain a NUL byte"};
    }
    const std::string program(script);
    const std::string resultName = shapeName.empty() ? std::string(kCsgDefaultShapeName) : std::string(shapeName);

    std::scoped_lock lock(g_csgMutex);
    if (const std::string& problem = InterpretorSetup(); !problem.empty())
    {
        return {{}, Detail::CsgEvaluationError::NotSupported, problem};
    }
    Draw_Interpretor& interpretor = Draw::GetInterpretor();

    // Keep an empty result binding until this script assigns the requested shape.
    DBRep::Set(resultName.c_str(), TopoDS_Shape());

    try
    {
        if (const int rc = interpretor.Eval(program.c_str()); rc != kTclOk)
        {
            const char* const message = interpretor.Result();
            return {{}, Detail::CsgEvaluationError::InvalidArgument,
                    std::string("CSG script failed: ") + (message ? message : "no error message")};
        }
    }
    catch (const Standard_Failure& failure)
    {
        // Commands report malformed arguments by raising instead of returning an error code.
        return {{}, Detail::CsgEvaluationError::InvalidArgument,
                "CSG script failed: " + FailureText(failure)};
    }

    // DBRep::Get takes the name by non-const pointer reference (it reports it back on error).
    // Reading before the scope ends is required: the lookup goes through the variable.
    const char* namePtr = resultName.c_str();
    const TopoDS_Shape shape = DBRep::Get(namePtr);
    if (shape.IsNull())
    {
        return {{}, Detail::CsgEvaluationError::NotFound,
                "CSG script produced no shape named '" + resultName + "'"};
    }
    // The worker exits immediately after serializing this shape.
    return {shape, Detail::CsgEvaluationError::None, {}};
}

std::size_t CsgBankExtent()
{
    std::scoped_lock lock(g_csgMutex);
    return static_cast<std::size_t>(Draw::Drawables().Extent());
}
}  // namespace HsBa::Slicer

#else  // !USE_OCCT_DRAW

namespace HsBa::Slicer
{
TopoDS_Shape ShapeFromCsgScript(std::string_view, std::string_view)
{
    throw NotSupportedError(
        "CSG scripts need OpenCASCADE built with the DRAW Test Harness (vcpkg feature opencascade[tcl])");
}

std::size_t CsgBankExtent()
{
    return 0;
}
}  // namespace HsBa::Slicer

#endif  // USE_OCCT_DRAW
