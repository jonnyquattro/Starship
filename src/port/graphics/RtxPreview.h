#pragma once
namespace Fast { class Interpreter; }
namespace RtxPreview {
void Install(Fast::Interpreter* interpreter);
void Shutdown();
const char* Status();
}
