#pragma once

struct SDL_Renderer;

namespace reflex {
enum Mode { Off, On, Boost };

#if defined(_WIN32) && defined(_WIN64)
bool open(SDL_Renderer* renderer);
bool available();
bool set_mode(Mode mode);
Mode mode();
void discard();
void wait();
void begin();
void input();
void submit();
void before_present(SDL_Renderer* renderer);
void after_present();
void close();
#else
inline bool open(SDL_Renderer*) { return false; }
inline bool available() { return false; }
inline bool set_mode(Mode) { return false; }
inline Mode mode() { return Off; }
inline void discard() {}
inline void wait() {}
inline void begin() {}
inline void input() {}
inline void submit() {}
inline void before_present(SDL_Renderer*) {}
inline void after_present() {}
inline void close() {}
#endif
}
