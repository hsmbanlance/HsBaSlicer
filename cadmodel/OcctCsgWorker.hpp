#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include <TopoDS_Shape.hxx>

namespace HsBa::Slicer::Detail
{
enum class CsgEvaluationError : char
{
    None = '\0',
    InvalidArgument = 'I',
    NotFound = 'N',
    NotSupported = 'S'
};

struct CsgEvaluationResult
{
    TopoDS_Shape shape;
    CsgEvaluationError error = CsgEvaluationError::None;
    std::string message;
};

CsgEvaluationResult EvaluateCsgScriptInProcess(std::string_view script, std::string_view shapeName);
int ExecuteCsgWorker(const std::filesystem::path& requestPath, const std::filesystem::path& resultPath,
                     const std::filesystem::path& errorPath);
}  // namespace HsBa::Slicer::Detail
