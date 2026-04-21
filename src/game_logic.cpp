#include "game_logic.h"

namespace {

// 游戏逻辑原理:
// 1. 这一层完全不关心屏幕像素怎么画, 只关心“棋盘状态如何变化”.
// 2. 输入是一份 GameState, 输出仍然是修改后的 GameState 或一个推荐落点.
// 3. 这样做的好处是:
//    - AI 可以只基于棋盘状态思考
//    - UI 可以在任何时候读取状态并决定怎么显示
//    - 逻辑层可测试性更强, 不依赖硬件

// 简单的伪随机状态，用在 Easy / Normal 的随机选点里。
uint32_t rngState = 0xA5A5F00Du;

Move invalid_move() {
    // 用一个统一的“无效落子”表示找不到可用位置。
    Move move = {-1, -1, false};
    return move;
}

Move make_move(int row, int col) {
    // 构造一个有效落子。
    Move move = {row, col, true};
    return move;
}

void clear_win_line(GameState& state) {
    // 每次开局或平局时，都要把胜利线状态清掉。
    state.winLine.active = false;
    state.winLine.row0 = 0;
    state.winLine.col0 = 0;
    state.winLine.row1 = 0;
    state.winLine.col1 = 0;
}

bool board_is_full(const GameState& state) {
    // 只要还有一个空格，就说明棋盘还没满。
    // 井字棋最多只有 9 个格子, 直接遍历是最简单稳定的做法。
    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            if (state.board[row][col] == ' ') {
                return false;
            }
        }
    }
    return true;
}

bool find_winner_line(const GameState& state, char player, WinLine& line) {
    // 判胜原理:
    // 井字棋只有 8 种胜利线:
    // 3 行 + 3 列 + 2 条对角线
    // 所以直接把这 8 种情况检查一遍就够了.

    // 先查三行。
    for (int i = 0; i < BOARD_SIZE; i++) {
        if (state.board[i][0] == player &&
            state.board[i][1] == player &&
            state.board[i][2] == player) {
            line.active = true;
            line.row0 = i;
            line.col0 = 0;
            line.row1 = i;
            line.col1 = 2;
            return true;
        }
    }

    // 再查三列。
    for (int i = 0; i < BOARD_SIZE; i++) {
        if (state.board[0][i] == player &&
            state.board[1][i] == player &&
            state.board[2][i] == player) {
            line.active = true;
            line.row0 = 0;
            line.col0 = i;
            line.row1 = 2;
            line.col1 = i;
            return true;
        }
    }

    // 主对角线。
    if (state.board[0][0] == player &&
        state.board[1][1] == player &&
        state.board[2][2] == player) {
        line.active = true;
        line.row0 = 0;
        line.col0 = 0;
        line.row1 = 2;
        line.col1 = 2;
        return true;
    }

    // 副对角线。
    if (state.board[0][2] == player &&
        state.board[1][1] == player &&
        state.board[2][0] == player) {
        line.active = true;
        line.row0 = 0;
        line.col0 = 2;
        line.row1 = 2;
        line.col1 = 0;
        return true;
    }

    return false;
}

char winner_now(const GameState& state) {
    // 这里只关心“现在谁赢了”，不关心具体画哪条线，
    // 所以临时用一个局部 WinLine 接结果即可。
    WinLine line = {false, 0, 0, 0, 0};
    if (find_winner_line(state, PLAYER_X, line)) {
        return PLAYER_X;
    }
    if (find_winner_line(state, PLAYER_O, line)) {
        return PLAYER_O;
    }
    return ' ';
}

uint32_t next_random() {
    // 线性同余生成器：够轻量，适合这种小项目。
    // 对井字棋来说, 我们并不追求密码学级别随机性,
    // 只要能让 Easy / Normal 的选点别太死板就够了。
    rngState = rngState * 1664525u + 1013904223u;
    return rngState;
}

int random_index(int limit) {
    if (limit <= 0) {
        return 0;
    }
    return static_cast<int>(next_random() % static_cast<uint32_t>(limit));
}

Move random_empty_move(GameState& state) {
    // 先把所有空位收集起来，再随机挑一个。
    // 这样能保证 Easy 模式一定只会落在合法空位上。
    Move options[BOARD_SIZE * BOARD_SIZE];
    int count = 0;

    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            if (state.board[row][col] == ' ') {
                options[count++] = make_move(row, col);
            }
        }
    }

    if (count == 0) {
        return invalid_move();
    }

    return options[random_index(count)];
}

Move find_winning_move(GameState& state, char player) {
    // 试下每个空位：如果把它填成 player 后立刻获胜，
    // 那这个位置就是“当前一步能赢”的点。
    //
    // 原理上这是一种 1 步前瞻:
    // 不搜索整棵博弈树, 只判断“这一步下完会不会直接结束比赛”。
    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            if (state.board[row][col] != ' ') {
                continue;
            }

            state.board[row][col] = player;
            bool wins = winner_now(state) == player;
            state.board[row][col] = ' ';

            if (wins) {
                return make_move(row, col);
            }
        }
    }

    return invalid_move();
}

Move choose_normal_move(GameState& state) {
    // Normal 模式不用完整搜索，而是按常见井字棋规则选点：
    // 1. 自己能赢就先赢
    // 2. 玩家下一步能赢就先堵
    // 3. 中心优先
    // 4. 角优先
    // 5. 最后再选边
    //
    // 这种规则法的特点:
    // - 计算量非常小
    // - 体验明显比纯随机强
    // - 但仍然可能被高手抓到非最优走法
    Move move = find_winning_move(state, PLAYER_O);
    if (move.valid) {
        return move;
    }

    move = find_winning_move(state, PLAYER_X);
    if (move.valid) {
        return move;
    }

    if (state.board[1][1] == ' ') {
        // 中心点在井字棋里价值最高，能抢就抢。
        return make_move(1, 1);
    }

    const int corners[4][2] = {
        {0, 0}, {0, 2}, {2, 0}, {2, 2}
    };
    Move options[4];
    int count = 0;

    for (int i = 0; i < 4; i++) {
        int row = corners[i][0];
        int col = corners[i][1];
        if (state.board[row][col] == ' ') {
            // 先把还能下的角都收集起来，再随机挑一个。
            options[count++] = make_move(row, col);
        }
    }

    if (count > 0) {
        return options[random_index(count)];
    }

    const int edges[4][2] = {
        {0, 1}, {1, 0}, {1, 2}, {2, 1}
    };
    count = 0;

    for (int i = 0; i < 4; i++) {
        int row = edges[i][0];
        int col = edges[i][1];
        if (state.board[row][col] == ' ') {
            // 角没有了才考虑边。
            options[count++] = make_move(row, col);
        }
    }

    if (count > 0) {
        return options[random_index(count)];
    }

    return random_empty_move(state);
}

int minimax(GameState& state, bool aiMax, int depth) {
    // Hard 模式会把整个井字棋博弈树搜索完。
    // 因为井字棋状态空间很小，所以这么做完全可行。
    //
    // minimax 原理:
    // - 轮到 AI 时, 假设 AI 总选“对自己最有利”的分支
    // - 轮到玩家时, 假设玩家总选“对 AI 最不利”的分支
    // 这样递归到底后, 就能反推出当前最稳妥的一步.
    char winner = winner_now(state);
    if (winner == PLAYER_O) {
        // AI 胜利时，越早赢分数越高。
        return 10 - depth;
    }
    if (winner == PLAYER_X) {
        // 玩家胜利时，越晚输越“没那么差”。
        return depth - 10;
    }
    if (board_is_full(state)) {
        // 平局记 0 分。
        return 0;
    }

    if (aiMax) {
        // AI 回合：尽量把分数选到最大。
        int best = -1000;

        for (int row = 0; row < BOARD_SIZE; row++) {
            for (int col = 0; col < BOARD_SIZE; col++) {
                if (state.board[row][col] != ' ') {
                    continue;
                }

                // 假设 AI 下在这里，然后递归看后续局面评分。
                // 这里是“试探性落子”:
                // 先修改棋盘 -> 递归评分 -> 再恢复现场.
                state.board[row][col] = PLAYER_O;
                int score = minimax(state, false, depth + 1);
                state.board[row][col] = ' ';

                if (score > best) {
                    best = score;
                }
            }
        }

        return best;
    }

    // 玩家回合：假设玩家总会选择让 AI 最难受的走法。
    int best = 1000;

    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            if (state.board[row][col] != ' ') {
                continue;
            }

            // 模拟玩家在这个位置落子。
            // 这一步和上面 AI 分支对称, 本质上也是“试探 + 回溯”。
            state.board[row][col] = PLAYER_X;
            int score = minimax(state, true, depth + 1);
            state.board[row][col] = ' ';

            if (score < best) {
                best = score;
            }
        }
    }

    return best;
}

Move choose_hard_move(GameState& state) {
    // 枚举 AI 当前所有合法位置，挑出 minimax 评分最高的一步。
    // 所以 Hard 模式不是“随机里选个好点”, 而是真正比较所有可走分支。
    Move bestMove = invalid_move();
    int bestScore = -1000;

    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            if (state.board[row][col] != ' ') {
                continue;
            }

            // 尝试把 O 下在这里，然后计算这个分支的最终质量。
            state.board[row][col] = PLAYER_O;
            int score = minimax(state, false, 0);
            state.board[row][col] = ' ';

            if (!bestMove.valid || score > bestScore) {
                bestScore = score;
                bestMove = make_move(row, col);
            }
        }
    }

    return bestMove;
}

}  // namespace

void game_reset(GameState& state, PlayMode mode, Difficulty difficulty) {
    // 开新局时重置所有动态状态。
    // 这里不会去清空外部的界面状态, 只负责一局棋本身的数据初始化。
    state.mode = mode;
    state.difficulty = difficulty;
    state.currentPlayer = PLAYER_X;
    state.gameOver = false;
    state.result = ' ';
    clear_win_line(state);

    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            state.board[row][col] = ' ';
        }
    }
}

bool game_apply_move(GameState& state, int row, int col) {
    // 越界、已结束、落在非空位置，都视为非法操作。
    if (row < 0 || row >= BOARD_SIZE || col < 0 || col >= BOARD_SIZE) {
        return false;
    }
    if (state.gameOver || state.board[row][col] != ' ') {
        return false;
    }

    // 先真正把棋子写进棋盘。
    state.board[row][col] = state.currentPlayer;

    // 如果这一手刚好连成三子，记录胜者和胜利线。
    // 这里先判断胜利, 再判断平局, 顺序不能反:
    // 因为最后一手既可能填满棋盘, 也可能同时形成胜利线.
    WinLine line = {false, 0, 0, 0, 0};
    if (find_winner_line(state, state.currentPlayer, line)) {
        state.gameOver = true;
        state.result = state.currentPlayer;
        state.winLine = line;
        return true;
    }

    if (board_is_full(state)) {
        // 棋盘满了但没人赢，就是平局。
        state.gameOver = true;
        state.result = 'D';
        clear_win_line(state);
        return true;
    }

    // 否则轮到另一个玩家。
    state.currentPlayer = (state.currentPlayer == PLAYER_X) ? PLAYER_O : PLAYER_X;
    return true;
}

bool game_is_ai_turn(const GameState& state) {
    // 只有单人模式下，O 才代表 AI。
    // 这也意味着目前项目里默认“玩家永远是 X, AI 永远是 O”。
    return state.mode == PlayMode::SinglePlayer &&
           !state.gameOver &&
           state.currentPlayer == PLAYER_O;
}

Move game_choose_ai_move(GameState& state) {
    // 根据难度切换不同策略。
    // 这里相当于一个简单策略分发器.
    if (state.difficulty == Difficulty::Easy) {
        return random_empty_move(state);
    }
    if (state.difficulty == Difficulty::Normal) {
        return choose_normal_move(state);
    }
    return choose_hard_move(state);
}

const char* game_difficulty_name(Difficulty difficulty) {
    // UI 里直接复用这一份文本，避免到处手写字符串。
    if (difficulty == Difficulty::Easy) {
        return "EASY";
    }
    if (difficulty == Difficulty::Normal) {
        return "NORMAL";
    }
    return "HARD";
}

void game_mix_random_seed(uint32_t value) {
    // 把按键时机混进随机种子，避免每次启动后 Easy / Normal 走法完全一致。
    // 即使用户每次都按同样顺序操作, 按下时机的细微差别也能带来不同随机序列。
    rngState ^= value + 0x9E3779B9u + (rngState << 6) + (rngState >> 2);
    if (rngState == 0u) {
        // 避免随机状态退化成 0。
        rngState = 0xA5A5F00Du;
    }
}
