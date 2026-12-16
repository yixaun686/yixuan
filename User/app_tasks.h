#ifndef __APP_TASKS_H
#define __APP_TASKS_H

/* 创建 5 个子任务和 1 个主任务（主任务按 10ms 时间片轮转控制子任务） */
void AppTasks_Create(void);

#endif /* __APP_TASKS_H */
