#pragma once
// وضع المبرمج: the developer draws a level on a grid of 2 m squares, floor by floor — corridors, shops, a lobby, elevators,
// escalators, stairs, doors, houses, apartments, garages, rooms, warehouses, the security room, the exit — names the places, puts
// the start, the tapes and the shadows, and plays it: the game builds it in 3D from the squares (walls where places meet, glass
// shop fronts, doors that open, escalators and stairs to the floor above, elevators that go up and down).
#include <string>
#include <vector>
#include <glm/glm.hpp>

namespace tlr {
class Mall;
enum Cell : unsigned char { C_EMPTY, C_CORRIDOR, C_SHOP, C_LOBBY, C_LIFT, C_ESCALATOR, C_STAIRS, C_DOOR, C_HOUSE, C_APARTMENT, C_GARAGE, C_ROOM, C_WAREHOUSE, C_GUARD, C_EXIT, C_DOUBLEDOOR, C_SHOPSTORE, C_BATH, C_COUNT };   // door: 1 m · double door: 2 m (two squares) · a shop's storeroom (behind it)
enum Edge : unsigned char { E_AUTO, E_DOOR, E_DOUBLE, E_WALL };
enum Mark : unsigned char { K_NONE, K_START, K_TAPE, K_ENEMY, K_ITEM };
const char* cellName(int c);
struct DevMap {
  static constexpr int W = 192, H = 112, F = 5;   // one square = one real metre: 192 × 112 m, five floors
  unsigned char cell[F][H][W] = {}, mark[F][H][W] = {}; unsigned char dir[F][H][W] = {};   // dir: an escalator's / stair's way up (0 +x · 1 −x · 2 +z · 3 −z)
  // the lines between squares: 0 as the places decide (a 20 cm wall where two places meet) · 1 a door (1 m) · 2 a double door (two lines side by side, 2 m) · 3 a wall
  // edgeV[f][y][x]: the line on the left of square (x, y) · edgeH[f][y][x]: the line above it
  unsigned char edgeV[F][H][W + 1] = {}, edgeH[F][H + 1][W] = {};
  std::vector<std::pair<glm::ivec3, std::string>> names;   // a cell of a place → its name (the whole place takes it)
  std::string nameAt(int f, int x, int y) const;
  bool load(const std::string& file); bool save(const std::string& file) const;
  void sample();   // the mall as agreed (15 shops a side a floor: 5 · corridor · 5 · corridor · 5), to start from
  bool sameUnit(int f, int x0, int y0, int x1, int y1) const { return cell[f][y0][x0] == cell[f][y1][x1] && ((cell[f][y0][x0] != 2 && cell[f][y0][x0] != 16) || dir[f][y0][x0] == dir[f][y1][x1]); }   // two shops side by side are two shops (told apart by their number)
  bool empty() const;
};
void devBuild(Mall& m, const DevMap& d);   // the level from the squares
// the editor (main menu → وضع المبرمج): returns 1 play the map, 2 back to the menu, 0 still editing
int devEditor(DevMap& d, const std::string& file, float dt);
}
