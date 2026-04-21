#pragma once

// 这个头文件只放“大家都要用”的基础类型，
// 这样主流程、显示模块、AI 模块可以共用同一份状态定义。
constexpr int BOARD_SIZE = 3;
constexpr char PLAYER_X = 'X';
constexpr char PLAYER_O = 'O';

enum class ScreenState {
    Splash,            // 开机欢迎页
    ModeSelect,        // 单人 / 双人模式选择页
    DifficultySelect,  // 单人模式下的难度选择页
    Playing            // 正在对局
};

enum class PlayMode {
    None,          // 还没有正式开始一局
    SinglePlayer,  // 人机对战
    TwoPlayer      // 双人对战
};

enum class Difficulty {
    Easy,    // 随机下子
    Normal,  // 规则法
    Hard     // Minimax 最优解
};

struct Move {
    int row;    // 棋盘行号 0~2
    int col;    // 棋盘列号 0~2
    bool valid; // 这个落子是否有效
};

struct WinLine {
    bool active; // 是否需要在屏幕上绘制胜利连线
    int row0;    // 连线起点所在的棋盘行
    int col0;    // 连线起点所在的棋盘列
    int row1;    // 连线终点所在的棋盘行
    int col1;    // 连线终点所在的棋盘列
};

struct GameState {
    char board[BOARD_SIZE][BOARD_SIZE]; // 3x3 棋盘，空位用空格表示
    char currentPlayer;                 // 当前轮到谁下：X 或 O
    bool gameOver;                      // 当前这一局是否已经结束
    char result;                        // PLAYER_X、PLAYER_O、'D'(平局) 或空格
    WinLine winLine;                    // 结束时要不要画出胜利线
    PlayMode mode;                      // 当前这一局是单人还是双人
    Difficulty difficulty;              // 单人模式下使用的 AI 难度
};
