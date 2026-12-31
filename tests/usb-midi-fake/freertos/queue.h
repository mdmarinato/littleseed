// SPDX-License-Identifier: MIT
#pragma once
#include "FreeRTOS.h"
#include <cstring>
#include <deque>
#include <memory>
#include <vector>
struct FakeQueue {
    unsigned capacity,size;
    std::deque<std::vector<uint8_t>> items;
};
using QueueHandle_t=FakeQueue*;
inline std::vector<std::unique_ptr<FakeQueue>> fakeQueues;
inline QueueHandle_t xQueueCreate(unsigned capacity,unsigned size) {
    auto q=std::make_unique<FakeQueue>();q->capacity=capacity;q->size=size;
    auto* result=q.get();fakeQueues.push_back(std::move(q));return result;
}
inline int xQueueSendToBack(QueueHandle_t q,const void* data,unsigned) {
    if (q->items.size()>=q->capacity) return pdFALSE;
    std::vector<uint8_t> item(q->size);std::memcpy(item.data(),data,q->size);
    q->items.push_back(std::move(item));return pdTRUE;
}
inline int xQueueOverwrite(QueueHandle_t q,const void* data) {
    q->items.clear();return xQueueSendToBack(q,data,0);
}
inline int xQueuePeek(QueueHandle_t q,void* data,unsigned) {
    if(q->items.empty()) return pdFALSE;
    std::memcpy(data,q->items.front().data(),q->size);return pdTRUE;
}
inline int xQueueReceive(QueueHandle_t q,void* data,unsigned wait) {
    if(xQueuePeek(q,data,wait)!=pdTRUE) return pdFALSE;
    q->items.pop_front();return pdTRUE;
}

inline unsigned uxQueueMessagesWaiting(QueueHandle_t q) {return unsigned(q->items.size());}
