// 打开视频的时间线: 设了 HX_MITEMITE_TRACE_OPEN (或 --bench-open 打开视频) 时, 每个阶段在 stdout 打一行
// "open-trace <进程启动后的毫秒> <阶段>", 同一阶段只打第一次. 不开时 mark 只读一个原子量
#pragma once

namespace mitemite::trace {

void enable();
bool enabled();
// what: 一个固定的阶段名 (字面量); detail 可为空
void mark(const char *what, const char *detail = nullptr);
// 该阶段已经打过
bool seen(const char *what);
// 从现在起重新计时并清掉已打过的阶段, 再打 what: 运行中的实例收到转交的文件时, 这次打开的各阶段照样打出来
void restart(const char *what);

} // namespace mitemite::trace
