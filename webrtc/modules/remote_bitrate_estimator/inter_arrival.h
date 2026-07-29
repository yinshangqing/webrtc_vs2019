/*
 *  Copyright (c) 2013 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 *
 *  到达间隔计算器 (Inter-Arrival)
 *
 *  功能:
 *  - 计算两个时间戳组之间的到达时间间隔差和大小差
 *  - 用于带宽估计中的延迟检测
 *
 *  核心概念:
 *  - Timestamp Group (时间戳组): 具有相近时间戳的连续数据包组成一个组
 *  - Delta (差值): 两个组之间的差值计算
 *
 *  工作原理:
 *  1. 将数据包按时间戳分组
 *  2. 当完成一组时，计算该组与前一组的:
 *     - timestamp_delta: 时间戳差
 *     - arrival_time_delta_ms: 到达时间差
 *     - packet_size_delta: 包大小差
 *  3. 这些差值用于检测网络延迟变化
 *
 *  应用场景:
 *  - RemoteBitrateEstimator 使用这些差值来检测拥塞
 *  - OveruseDetector 使用延迟变化来判断是否过度使用带宽
 */

#ifndef WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_INTER_ARRIVAL_H_
#define WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_INTER_ARRIVAL_H_

#include <cstddef>

#include "webrtc/base/constructormagic.h"
#include "webrtc/typedefs.h"

namespace webrtc {

// InterArrival - 到达间隔计算器
// 计算连续包组之间的时间戳差和大小差
//
// 时间戳是32位无符号数，速率由客户端定义
class InterArrival {
 public:
  // 构造函数
  // 参数:
  // - timestamp_group_length_ticks: 时间戳组长度(以时间戳为单位)
  // - timestamp_to_ms_coeff: 时间戳到毫秒的转换系数
  // - enable_burst_grouping: 是否启用突发分组
  InterArrival(uint32_t timestamp_group_length_ticks,
               double timestamp_to_ms_coeff,
               bool enable_burst_grouping);

  // 计算delta值
  // 返回: 如果计算了delta则返回true，如果当前组不完整或只有一个组则返回false
  // 参数:
  // - timestamp: 时间戳
  // - arrival_time_ms: 包到达本地时间
  // - packet_size: 包大小
  // - timestamp_delta (输出): 计算的时间戳差
  // - arrival_time_delta_ms (输出): 计算的到达时间差
  // - packet_size_delta (输出): 计算的包大小差
  bool ComputeDeltas(uint32_t timestamp,
                     int64_t arrival_time_ms,
                     size_t packet_size,
                     uint32_t* timestamp_delta,
                     int64_t* arrival_time_delta_ms,
                     int* packet_size_delta);

 private:
  // 时间戳组结构
  struct TimestampGroup {
    TimestampGroup()
        : size(0),
          first_timestamp(0),
          timestamp(0),
          complete_time_ms(-1) {}

    // 是否是组内的第一个包
    bool IsFirstPacket() const {
      return complete_time_ms == -1;
    }

    size_t size;                    // 组内总大小
    uint32_t first_timestamp;       // 组内第一个时间戳
    uint32_t timestamp;             // 组内最后一个时间戳
    int64_t complete_time_ms;       // 组完成时间
  };

  // 检查包是否按序到达
  bool PacketInOrder(uint32_t timestamp);

  // 检查是否是新的时间戳组
  bool NewTimestampGroup(int64_t arrival_time_ms, uint32_t timestamp) const;

  // 检查是否属于突发
  bool BelongsToBurst(int64_t arrival_time_ms, uint32_t timestamp) const;

  const uint32_t kTimestampGroupLengthTicks;   // 时间戳组长度
  TimestampGroup current_timestamp_group_;      // 当前时间戳组
  TimestampGroup prev_timestamp_group_;        // 前一个时间戳组
  double timestamp_to_ms_coeff_;               // 时间戳到毫秒转换系数
  bool burst_grouping_;                         // 是否启用突发分组

  RTC_DISALLOW_IMPLICIT_CONSTRUCTORS(InterArrival);
};
}  // namespace webrtc

#endif  // WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_INTER_ARRIVAL_H_
