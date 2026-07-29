/*
 *  Copyright (c) 2015 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

/*
 *  发送时间历史 (Send Time History) - 记录数据包发送时间以便延迟计算
 *
 *  功能概述:
 *  - 记录每个发送数据包的序列号、大小和发送时间
 *  - 在收到TransportFeedback反馈时查找对应的包信息
 *  - 自动清除过期的历史记录
 *
 *  在拥塞控制中的作用:
 *  1. PacketRouter分配transport-wide序列号
 *  2. 包发送后,OnSentPacket记录发送时间
 *  3. 收到TransportFeedback后,通过GetInfo查找发送时间
 *  4. 计算(接收时间 - 发送时间)得到单向延迟
 *  5. 延迟变化用于OveruseDetector判断拥塞
 *
 *  数据结构:
 *  - 使用std::map<uint16_t, PacketInfo>存储序列号到信息的映射
 *  - PacketInfo包含: send_time_ms, size, probe_cluster_id等
 */

#ifndef WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_INCLUDE_SEND_TIME_HISTORY_H_
#define WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_INCLUDE_SEND_TIME_HISTORY_H_

#include <map>

#include "webrtc/base/constructormagic.h"
#include "webrtc/base/basictypes.h"
#include "webrtc/modules/remote_bitrate_estimator/include/remote_bitrate_estimator.h"

namespace webrtc {

// 发送时间历史记录
// 跟踪每个已发送包的发送时间以便后续计算延迟
class SendTimeHistory {
 public:
  SendTimeHistory(Clock* clock, int64_t packet_age_limit);
  virtual ~SendTimeHistory();

  // 添加新的包信息并移除过旧的记录
  // 参数: sequence_number-传输层序列号, length-包大小, probe_cluster_id-探测簇ID
  void AddAndRemoveOld(uint16_t sequence_number,
                       size_t length,
                       int probe_cluster_id);
  // 当包被发送时被调用
  // 参数: sequence_number-传输层序列号, timestamp-发送时间戳(毫秒)
  bool OnSentPacket(uint16_t sequence_number, int64_t timestamp);
  // 根据序列号查找已发送包的信息(用于填充接收时间)
  // packet参数必须非空且已设置sequence_number字段
  // Look up PacketInfo for a sent packet, based on the sequence number, and
  // populate all fields except for receive_time. The packet parameter must
  // thus be non-null and have the sequence_number field set.
  bool GetInfo(PacketInfo* packet, bool remove);
  // 清空所有历史记录
  void Clear();

 private:
  void EraseOld();
  void UpdateOldestSequenceNumber();

  Clock* const clock_;                    // 系统时钟(用于判断包是否过期)
  const int64_t packet_age_limit_;        // 包年龄限制(超过此时间的记录被清除)
  uint16_t oldest_sequence_number_;       // 最旧序列号(可能不是最低的)
  std::map<uint16_t, PacketInfo> history_; // 序列号到包信息的映射

  RTC_DISALLOW_COPY_AND_ASSIGN(SendTimeHistory);
};

}  // namespace webrtc
#endif  // WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_INCLUDE_SEND_TIME_HISTORY_H_
