#pragma once
#include <crashy/util/Platform.hpp>
#include "CrashHandler.hpp"
#include "Extensions.hpp"
#include "Report.hpp"
#include "builtin/FileSink.hpp"
#include "builtin/FileSinkExt.hpp"
#include "builtin/DisasmProvider.hpp"
#include "builtin/FunctionStartHelper.hpp"
#include "util/Demangle.hpp"
#include "util/Function.hpp"
#include "util/Memory.hpp"


// Platform includes
#ifdef CRASHY_IS_UNIX
# include "builtin/unix/DlAddrSymbolizer.hpp"
# include "builtin/unix/UnixSignalClassifier.hpp"
#endif

#ifdef CRASHY_IS_LINUX
// nothing
#endif

#ifdef CRASHY_IS_APPLE
# include "module/MachOModule.hpp"
#endif

// concrete platforms
#ifdef CRASHY_IS_ANDROID
# include "builtin/android/AndroidAbortClassifier.hpp"
#elif defined(CRASHY_IS_MACOS)
# include "builtin/macos/AtosSymbolizer.hpp"
#elif defined(CRASHY_IS_IOS)
// nothing
#elif defined(CRASHY_IS_WINDOWS)
# include "builtin/windows/DbgHelpSymbolizer.hpp"
# include "builtin/windows/PEExportSymbolizer.hpp"
# include "builtin/windows/WindowsExceptionClassifier.hpp"
# include "builtin/windows/WindowsSymbolizerHelper.hpp"
# include "module/PEModule.hpp"
#endif
