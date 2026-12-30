// Duas DLLs de teste. needs_runtime fica em outra pasta e pede runtime_double, que só existe ao lado do executável.
#ifdef RUNTIME_DOUBLE
extern "C" __declspec(dllexport) int runtime_answer() { return 140; }
#else
extern "C" __declspec(dllimport) int runtime_answer();
extern "C" __declspec(dllexport) int asked_answer() { return runtime_answer(); }
#endif
