#include "mbed.h"
#include <cstdint>
#include <cstdio>

#include "display.h"
#include "game_logic.h"

// =========================
// 3x3 矩阵键盘接线
// 行线：
// A0 -> R1
// A1 -> R2
// A2 -> R3
//
// 列线：
// A5  -> C1
// D10 -> C2
// D11 -> C3
//
// 按键布局：
// 第一行：S1   S2   S3
// 第二行：S5   S6   S7
// 第三行：S9  S10  S11
// =========================
DigitalOut row1(A0);          // 键盘第 1 行
DigitalOut row2(A1);          // 键盘第 2 行
DigitalOut row3(A2);          // 键盘第 3 行

DigitalIn col1(A5, PullDown); // 键盘第 1 列
DigitalIn col2(D10, PullDown);// 键盘第 2 列
DigitalIn col3(D11, PullDown);// 键盘第 3 列

namespace {

// 应用主控原理:
// 1. main.cpp 不直接写 AI 细节, 也不直接管理 LCD 像素;
//    它只做“流程调度”: 读按键 -> 按当前界面分发 -> 调游戏逻辑 -> 调显示刷新.
// 2. 这样拆分以后, main.cpp 更像一个小型状态机控制器:
//    - currentScreen 决定当前处于哪个界面
//    - gameState 保存整局游戏状态
//    - display_* 负责把状态画出来
//    - game_* 负责修改状态

// 这一份状态就是当前整局应用的“唯一真相”。
GameState gameState;
// 当前所在界面。
ScreenState currentScreen = ScreenState::Splash;
// 记录用户最近一次选择的单人难度。
Difficulty selectedDifficulty = Difficulty::Normal;

bool is_top_row_key(int key) {
    // 键盘扫描后返回的是 0~8 的线性编号.
    // 其中 0~2 刚好对应实体键盘第一行.
    return key >= 0 && key <= 2;
}

bool is_middle_row_key(int key) {
    // 3~5 对应实体键盘第二行.
    return key >= 3 && key <= 5;
}

bool is_bottom_row_key(int key) {
    // 6~8 对应实体键盘第三行.
    return key >= 6 && key <= 8;
}

void open_mode_select() {
    // 只负责切换界面并触发重绘，不改动棋局。
    currentScreen = ScreenState::ModeSelect;
    display_draw_mode_select();
}

void open_difficulty_select() {
    // 只有选择单人模式后才会进入难度页。
    currentScreen = ScreenState::DifficultySelect;
    display_draw_difficulty_select();
}

void start_game(PlayMode mode) {
    // 开新局时会清空棋盘，并把先手固定为 X。
    // 这里特意保留 selectedDifficulty:
    // 双人模式虽然不使用 AI, 但不会破坏用户上一次选择的单人难度.
    game_reset(gameState, mode, selectedDifficulty);
    currentScreen = ScreenState::Playing;
    display_draw_game_screen(gameState);
}

void refresh_after_move(int row, int col) {
    // 落子后优先做局部刷新，避免每次都整屏重画。
    display_draw_cell(gameState, row, col);
    display_draw_status(gameState);

    if (gameState.gameOver) {
        // 只有分出胜负时才需要画胜利线。
        display_draw_win_line(gameState);
    }
}

void run_ai_turn() {
    // 保险判断：不是对局界面，或者本来就不是 AI 回合，直接返回。
    if (currentScreen != ScreenState::Playing || !game_is_ai_turn(gameState)) {
        return;
    }

    // 稍微停顿一下，避免 AI 看起来像“瞬移”落子。
    thread_sleep_for(180);

    // AI 的“思考结果”先由 game_logic 算出来,
    // main.cpp 只负责把这一步真正执行并刷新界面.
    Move move = game_choose_ai_move(gameState);
    if (move.valid && game_apply_move(gameState, move.row, move.col)) {
        refresh_after_move(move.row, move.col);
    }
}

void rows_low() {
    // 矩阵键盘扫描前先把所有行都拉低，避免串扰。
    // 原理:
    // 矩阵键盘本质是“行线”和“列线”的交点开关.
    // 如果多行同时处于高电平, 某些按键组合会让列线读数互相影响.
    row1 = 0;
    row2 = 0;
    row3 = 0;
}

int scan_key_raw() {
    // 逐行拉高，读取三列，得到当前按下的是哪个物理位置。
    // 原理:
    // 1. 先只让某一行输出高电平
    // 2. 再去读三根列线
    // 3. 哪一列被读到高电平, 就说明“当前这行 + 那一列”的交点按键被按下了
    //
    // 例如:
    // - row2 拉高时如果 col3 为高, 就说明按下的是第二行第三列, 返回索引 5
    rows_low();
    row1 = 1;
    wait_us(300);
    if (col1.read()) return 0;
    if (col2.read()) return 1;
    if (col3.read()) return 2;

    rows_low();
    row2 = 1;
    wait_us(300);
    if (col1.read()) return 3;
    if (col2.read()) return 4;
    if (col3.read()) return 5;

    rows_low();
    row3 = 1;
    wait_us(300);
    if (col1.read()) return 6;
    if (col2.read()) return 7;
    if (col3.read()) return 8;

    rows_low();
    return -1;
}

int get_key() {
    static int last = -1;
    // 先读一次原始值。
    int key = scan_key_raw();

    if (key != -1 && key != last) {
        // 简单消抖：延时后再读一次，两次一致才认为按下成功。
        // 原理:
        // 机械按键在按下/松开瞬间会有几毫秒抖动,
        // 如果不做消抖, 一次按下可能被识别成多次.
        thread_sleep_for(20);
        int confirmed = scan_key_raw();
        if (key == confirmed) {
            // 混入按键信息，让随机数序列更不死板。
            game_mix_random_seed(static_cast<uint32_t>((key + 1) * 97));
            last = key;
            return key;
        }
    }

    if (key == -1) {
        // 松手后清空 last，下一次同一个键才能再次触发。
        last = -1;
    }
    return -1;
}

void handle_splash_key(int key) {
    // 欢迎页按任意键都进入模式选择页。
    (void)key;
    open_mode_select();
}

void handle_mode_key(int key) {
    // 第一行进入单人，第二行进入双人。
    // 这里故意不用“某个单独按键”来选模式，
    // 而是把整行当成一个大按钮区域，操作更宽容。
    if (is_top_row_key(key)) {
        open_difficulty_select();
    } else if (is_middle_row_key(key)) {
        start_game(PlayMode::TwoPlayer);
    }
}

void handle_difficulty_key(int key) {
    // 单人模式里，S1 / S2 / S3 分别对应三档难度。
    // 第二行按键统一作为“返回”，这样用户不需要记太多特殊键位。
    if (key == 0) {
        selectedDifficulty = Difficulty::Easy;
        start_game(PlayMode::SinglePlayer);
    } else if (key == 1) {
        selectedDifficulty = Difficulty::Normal;
        start_game(PlayMode::SinglePlayer);
    } else if (key == 2) {
        selectedDifficulty = Difficulty::Hard;
        start_game(PlayMode::SinglePlayer);
    } else if (is_middle_row_key(key)) {
        open_mode_select();
    }
}

void handle_game_key(int key) {
    if (gameState.gameOver) {
        // 一局结束后，只允许第三行按键返回菜单，避免误触直接开下一局。
        if (is_bottom_row_key(key)) {
            open_mode_select();
        }
        return;
    }

    if (game_is_ai_turn(gameState)) {
        // AI 思考期间忽略玩家输入。
        return;
    }

    // 矩阵键盘的索引正好和棋盘 3x3 一一对应。
    // 例如:
    // key=0 -> (0,0)
    // key=4 -> (1,1)
    // key=8 -> (2,2)
    //
    // 所以可以直接用除法 / 取模完成映射.
    int row = key / BOARD_SIZE;
    int col = key % BOARD_SIZE;

    if (game_apply_move(gameState, row, col)) {
        refresh_after_move(row, col);
    }
}

void handle_key(int key) {
    // 根据当前界面，把同一个按键分发到不同处理逻辑。
    // 这就是典型的“状态机”写法:
    // 同一个物理输入, 在不同 screen 下含义不同.
    switch (currentScreen) {
        case ScreenState::Splash:
            handle_splash_key(key);
            break;
        case ScreenState::ModeSelect:
            handle_mode_key(key);
            break;
        case ScreenState::DifficultySelect:
            handle_difficulty_key(key);
            break;
        case ScreenState::Playing:
            handle_game_key(key);
            break;
        default:
            break;
    }
}

}  // namespace

int main() {
    printf("TicTacToe with menu and AI difficulty levels\r\n");

    // 上电后先初始化显示，再进入欢迎页。
    display_init();
    game_reset(gameState, PlayMode::None, selectedDifficulty);
    currentScreen = ScreenState::Splash;
    display_draw_splash();

    while (true) {
        // 单人模式下，只要轮到 AI，就优先执行 AI。
        // 这样可以保证:
        // - 玩家回合只处理玩家按键
        // - AI 回合不会被键盘输入打断
        if (currentScreen == ScreenState::Playing && game_is_ai_turn(gameState)) {
            run_ai_turn();
        } else {
            int key = get_key();
            if (key != -1) {
                handle_key(key);

                // 等待按键完全松开，避免一次长按触发多次。
                while (scan_key_raw() != -1) {
                    thread_sleep_for(5);
                }
            }
        }

        // 主循环留一个很小的空隙，减少空转占用。
        thread_sleep_for(5);
    }
}
