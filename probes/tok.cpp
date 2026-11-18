// The lexer's token number for a word of the .gui language: the number a widget's SetProperty compares against.
//   /probe?name=tok&arg=password,focus_on_visible     (12 = a word the lexer does not know)
// CStaticLexer::FindTok(CPdxStringView const&) is static, takes the view in x0 and returns an int (read whole,
// 2026-11-18). CPdxStringView = { const char*, int32 length, a flag byte }.
#include "game.h"

using namespace game;

extern "C" void probe_run(const Services* sv, void* sink) {
    struct View { const char* p; int n; unsigned char flag; };
    auto find_token = (int (*)(const View*))sv->sym("__ZN12CStaticLexer7FindTokERK14CPdxStringView");
    if (!find_token) { sv->out(sink, "a symbol is missing\n"); return; }
    std::string words = sv->arg;
    size_t start = 0;
    while (start <= words.size()) {
        size_t end = words.find(',', start);
        if (end == std::string::npos) end = words.size();
        const std::string word = words.substr(start, end - start);
        if (!word.empty()) {
            const View v{word.c_str(), (int)word.size(), 0};
            const int t = find_token(&v);
            sv->out(sink, "%s = %d (0x%x)\n", word.c_str(), t, t);
        }
        start = end + 1;
    }
}
