/*
 *  Copyright (c) 2016 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 *
 *  基于延迟的带宽估计器 (Delay-Based Bandwidth Estimation)
 *
 *  这是WebRTC拥塞控制的核心组件，用于发送端带宽估计
 *
 *  功能:
 *  - 基于包到达时间延迟变化来估计可用带宽
 *  - 检测网络拥塞状况
 *  - 处理探测包(Probe packets)来探测网络容量
 *
 *  核心组件:
 *  - InterArrival: 计算包间延迟差值
 *  - OveruseEstimator: 估计延迟偏移
 *  - OveruseDetector: 检测是否过度使用带宽
 *  - AimdRateControl: AIMD码率控制
 *
 *  工作流程:
 *  1. 接收数据包反馈(到达时间、发送时间、包大小)
 *  2. 通过InterArrival计算时间戳组之间的delta
 *  3. OveruseEstimator根据delta估计延迟偏移
 *  4. OveruseDetector根据偏移判断网络状态
 *  5. AimdRateControl根据检测结果调整码率
 *  6. 通知Observer新的带宽估计
 *
 *  探测机制:
 *  - 探测包用于在会话开始时快速估计带宽
 *  - 或在需要时探测网络容量上限
 *  - 分析发送时间和接收时间的比例来估计可用带宽
 */

#ifndef WEBRTC_MODULES_CONGESTION_CONTROLLER_DELAY_BASED_BWE_H_
#define WEBRTC_MODULES_CONGESTION_CONTROLLER_DELAY_BASED_BWE_H_

#include <list>
#include <map>
#include <memory>
#include <vector>

#include "webrtc/base/checks.h"
#include "webrtc/base/constructormagic.h"
#include "webrtc/base/criticalsection.h"
#include "webrtc/base/rate_statistics.h"
#include "webrtc/base/thread_checker.h"
#include "webrtc/modules/remote_bitrate_estimator/aimd_rate_control.h"
#include "webrtc/modules/remote_bitrate_estimator/include/remote_bitrate_estimator.h"
#include "webrtc/modules/remote_bitrate_estimator/inter_arrival.h"
#include "webrtc/modules/remote_bitrate_estimator/overuse_detector.h"
#include "webrtc/modules/remote_bitrate_estimator/overuse_estimator.h"
#include "webrtc/system_wrappers/include/critical_section_wrapper.h"

namespace webrtc {

class DelayBasedBwe : public RemoteBitrateEstimator {
 public:
  // 构造函数 - 需要一个Observer来接收带宽变化通知
  explicit DelayBasedBwe(RemoteBitrateObserver* observer);
  virtual ~DelayBasedBwe() {}

  // 处理数据包反馈向量(发送端带宽估计使用)
  void IncomingPacketFeedbackVector(
      const std::vector<PacketInfo>& packet_feedback_vector) override;

  // 处理单个数据包(接收端使用)
  void IncomingPacket(int64_t arrival_time_ms,
                      size_t payload_size,
                      const RTPHeader& header) override;

  // 处理带有探测簇ID的数据包
  void IncomingPacket(int64_t arrival_time_ms,
                      size_t payload_size,
                      const RTPHeader& header,
                      int probe_cluster_id);

  // 周期性处理 - 要求至少每隔一秒调用一次以正确处理流超时
  // 不能从ProcessThread分离(除非即将删除)
  void Process() override;
  int64_t TimeUntilNextProcess() override;

  // RTT更新
  void OnRttUpdate(int64_t avg_rtt_ms, int64_t max_rtt_ms) override;

  // 移除流
  void RemoveStream(uint32_t ssrc) override;

  // 获取最新带宽估计
  bool LatestEstimate(std::vector<uint32_t>* ssrcs,
                      uint32_t* bitrate_bps) const override;

  // 设置最小码率
  void SetMinBitrate(int min_bitrate_bps) override;

 private:
  // 探测数据结构 - 记录探测包的信息
  struct Probe {
    Probe(int64_t send_time_ms,
          int64_t recv_time_ms,
          size_t payload_size,
          int cluster_id)
        : send_time_ms(send_time_ms),
          recv_time_ms(recv_time_ms),
          payload_size(payload_size),
          cluster_id(cluster_id) {}
    int64_t send_time_ms;     // 发送时间
    int64_t recv_time_ms;     // 接收时间
    size_t payload_size;      // 包大小
    int cluster_id;           // 探测簇ID
  };

  // 探测簇数据结构 - 对应一次探测发送
  struct Cluster {
    Cluster()
        : send_mean_ms(0.0f),
          recv_mean_ms(0.0f),
          mean_size(0),
          count(0),
          num_above_min_delta(0) {}

    // 计算发送码率(bps)
    int GetSendBitrateBps() const {
      RTC_CHECK_GT(send_mean_ms, 0.0f);
      return mean_size * 8 * 1000 / send_mean_ms;
    }

    // 计算接收码率(bps)
    int GetRecvBitrateBps() const {
      RTC_CHECK_GT(recv_mean_ms, 0.0f);
      return mean_size * 8 * 1000 / recv_mean_ms;
    }

    float send_mean_ms;       // 平均发送间隔
    float recv_mean_ms;       // 平均接收间隔
    size_t mean_size;        // 平均包大小
    int count;               // 包数量
    int num_above_min_delta; // 超过最小delta的数量
  };

  typedef std::map<uint32_t, int64_t> Ssrcs;  // SSRC到时间的映射

  // 探测结果
  enum class ProbeResult { kBitrateUpdated, kNoUpdate };

  // 添加簇到列表
  static void AddCluster(std::list<Cluster>* clusters, Cluster* cluster);

  // 处理数据包信息
  void IncomingPacketInfo(int64_t arrival_time_ms,
                          uint32_t send_time_24bits,
                          size_t payload_size,
                          uint32_t ssrc,
                          int probe_cluster_id);

  // 计算探测簇
  void ComputeClusters(std::list<Cluster>* clusters) const;

  // 找到最佳探测
  std::list<Cluster>::const_iterator FindBestProbe(
      const std::list<Cluster>& clusters) const;

  // 处理探测簇 - 返回是否更新了码率估计
  ProbeResult ProcessClusters(int64_t now_ms) EXCLUSIVE_LOCKS_REQUIRED(&crit_);

  // 判断码率是否在提高
  bool IsBitrateImproving(int probe_bitrate_bps) const
      EXCLUSIVE_LOCKS_REQUIRED(&crit_);

  // 超时流处理
  void TimeoutStreams(int64_t now_ms) EXCLUSIVE_LOCKS_REQUIRED(&crit_);

  rtc::ThreadChecker network_thread_;                              // 网络线程检查器
  RemoteBitrateObserver* const observer_;                            // 带宽变化观察者
  std::unique_ptr<InterArrival> inter_arrival_;                   // 到达间隔计算
  std::unique_ptr<OveruseEstimator> estimator_;                   // 延迟偏移估计器
  OveruseDetector detector_;                                        // 过度使用检测器
  RateStatistics incoming_bitrate_;                                // 进入码率统计
  std::vector<int> recent_propagation_delta_ms_;                  // 最近传播延迟
  std::vector<int64_t> recent_update_time_ms_;                    // 最近更新时间
  std::list<Probe> probes_;                                        // 探测包列表
  size_t total_probes_received_;                                   // 已接收探测包总数
  int64_t first_packet_time_ms_;                                  // 首个包时间
  int64_t last_update_ms_;                                        // 最后更新时间

  rtc::CriticalSection crit_;                                       // 临界区
  Ssrcs ssrcs_ GUARDED_BY(&crit_);                                 // SSRC映射
  AimdRateControl remote_rate_ GUARDED_BY(&crit_);                 // AIMD速率控制

  RTC_DISALLOW_IMPLICIT_CONSTRUCTORS(DelayBasedBwe);
};

}  // namespace webrtc

#endif  // WEBRTC_MODULES_CONGESTION_CONTROLLER_DELAY_BASED_BWE_H_
