// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace Core::Loader {
class SymbolsResolver;
}
namespace Libraries::OfflineStubs {
void RegisterLib(Core::Loader::SymbolsResolver* sym);
}
