/*
 *  Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 *
 *  远程带宽估计器 - WebRTC接收端带宽估计核心接口
 *
 *  功能概述:
 *  - 估计接收流的可用带宽
 *  - 检测网络拥塞状况
 *  - 向发送端反馈带宽估计信息(通过RTCP REMB或其他机制)
 *
 *  实现类:
 *  - RemoteBitrateEstimatorAbsSendTime: 使用绝对发送时间扩展进行估计
 *  - RemoteBitrateEstimatorSingleStream: 使用单流时间戳偏移进行估计
 *  - DelayBasedBwe: 基于延迟的带宽估计(发送端使用)
 *
 *  核心概念:
 *  - inter_arrival: 到达间隔计算，计算包间延迟变化
 *  - overuse_detector: 过度使用检测器，根据延迟变化检测拥塞
 *  - aimd_rate_control: AIMD码率控制(加法增加，乘法减少)
 */

// This class estimates the incoming available bandwidth.

#ifndef WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_INCLUDE_REMOTE_BITRATE_ESTIMATOR_H_
#define WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_INCLUDE_REMOTE_BITRATE_ESTIMATOR_H_

#include <map>
#include <vector>

#include "webrtc/common_types.h"
#include "webrtc/modules/include/module.h"
#include "webrtc/modules/include/module_common_types.h"
#include "webrtc/modules/rtp_rtcp/include/rtp_rtcp_defines.h"
#include "webrtc/typedefs.h"

namespace webrtc {

class Clock;

// RemoteBitrateObserver - 远程带宽变化观察者接口
// 当接收到新的带宽估计时，会调用此接口通知观察者
// 观察者通常是Call层或RTP/RTCP模块，用于调整发送策略
class RemoteBitrateObserver {
 public:
  // 当接收通道组有新的带宽估计时调用
  // 参数:
  // - ssrcs: 相关的SSRC列表
  // - bitrate: 估计的带宽值(bps)
  virtual void OnReceiveBitrateChanged(const std::vector<uint32_t>& ssrcs,
                                       uint32_t bitrate) = 0;

  virtual ~RemoteBitrateObserver() {}
};

// TODO(holmer): Remove when all implementations have been updated.
struct ReceiveBandwidthEstimatorStats {};

// RemoteBitrateEstimator - 远程带宽估计器基类
// 继承自CallStatsObserver和Module，支持周期性处理
//
// 主要功能:
// 1. 接收每个数据包的到达信息
// 2. 更新进入的负载码率估计
// 3. 检测过度使用(over-use)状况
// 4. 当检测到过度使用时，更新远程带宽估计
//
// 使用方法:
// - 调用IncomingPacket()处理每个到达的RTP包
// - 调用LatestEstimate()获取当前带宽估计
// - 当SSRC不再需要时调用RemoveStream()
class RemoteBitrateEstimator : public CallStatsObserver, public Module {
 public:
  // 默认最小码率(30kbps)
  static const int kDefaultMinBitrateBps = 30000;
  virtual ~RemoteBitrateEstimator() {}

  // 处理数据包反馈向量(用于发送端带宽估计)
  virtual void IncomingPacketFeedbackVector(
      const std::vector<PacketInfo>& packet_feedback_vector) {
    assert(false);
  }

  // 每个包到达时调用 - 更新码率估计和over-use检测器
  // 参数:
  // - arrival_time_ms: 包到达时间(任意时间基准)
  // - payload_size: 包大小(不含头部)
  // - header: RTP头部信息
  //
  // 注意: 如果检测到over-use，会更新远程带宽估计
  virtual void IncomingPacket(int64_t arrival_time_ms,
                              size_t payload_size,
                              const RTPHeader& header) = 0;

  // 移除指定SSRC的所有数据
  virtual void RemoveStream(uint32_t ssrc) = 0;

  // 获取当前带宽估计
  // 返回值: 如果存在有效估计返回true，并设置bitrate_bps
  // - ssrcs: 当前接收的SSRC列表
  // - bitrate_bps: 估计的负载码率(bps)
  virtual bool LatestEstimate(std::vector<uint32_t>* ssrcs,
                              uint32_t* bitrate_bps) const = 0;

  // 获取统计信息(已废弃)
  virtual bool GetStats(ReceiveBandwidthEstimatorStats* output) const {
    return false;
  }

  // 设置最小码率下限
  virtual void SetMinBitrate(int min_bitrate_bps) = 0;

 protected:
  // 处理间隔(500ms)
  static const int64_t kProcessIntervalMs = 500;
  // 流超时时间(2000ms) - 超过此时间无数据则视为超时
  static const int64_t kStreamTimeOutMs = 2000;
};

}  // namespace webrtc

#endif  // WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_INCLUDE_REMOTE_BITRATE_ESTIMATOR_H_
