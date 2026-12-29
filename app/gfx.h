// Desenho simples em memória (1280x720 RGBA), igual no Switch e no PC.
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
struct Color { uint8_t r, g, b, a = 255; };
class Canvas {
public:
    static constexpr int W = 1280, H = 720;
    std::vector<uint32_t> px = std::vector<uint32_t>(W * H);
    void fonts(const std::vector<const void*>& files);     // a primeira que tiver a letra vale
    void clear(Color c) { rect(0, 0, W, H, c); }
    void rect(int x, int y, int w, int h, Color c, int radius = 0);
    int text(int x, int y, int size, Color c, const std::string& s, int maxW = 0);   // y = topo da linha; devolve a largura
    int measure(int size, const std::string& s);
    std::vector<std::string> wrap(int size, const std::string& s, int maxW);
private:
    struct Glyph { int w, h, x, y; float adv; std::vector<uint8_t> a; };
    std::unordered_map<uint32_t, Glyph> cache;
    const Glyph& glyph(int size, uint32_t cp); float ascent(int size);
};
