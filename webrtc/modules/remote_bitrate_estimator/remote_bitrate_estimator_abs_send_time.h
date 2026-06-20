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
 *  绝对发送时间远程带宽估计器 - 使用Abs-send-time RTP扩展字段进行带宽估计
 *
 *  核心技术:
 *  - Abs-send-time: RTP扩展头字段,记录发送端的高精度时间戳(24位,精度180us)
 *  - 接收端通过比较连续包的发送时间差和接收时间差来判断拥塞
 *
 *  与传统方法的区别:
 *  - 传统TOF(Time Of Flight)方法依赖RTCP中的NTP时间戳,精度较低
 *  - Abs-send-time每包携带,延迟更低,估计更准确
 *
 *  工作流程:
 *  1. 每个RTP包到达时,提取abs-send-time扩展和到达时间
 *  2. InterArrival计算包间发送/接收间隔差值
 *  3. OveruseEstimator估计延迟偏移趋势
 *  4. OveruseDetector判断网络状态(正常/未充分利用/过度使用)
 *  5. AimdRateControl根据状态调整目标码率
 *  6. 通过RemoteBitrateObserver回调通知上层新的估计值
 *
 *  探测处理:
 *  - 支持probe_cluster_id机制处理主动探测包
 *  - 探测包以高码率发送,用于快速测量网络容量
 *  - 探测结果可能会覆盖常规的AIMD估计
 */

#ifndef WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_REMOTE_BITRATE_ESTIMATOR_ABS_SEND_TIME_H_
#define WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_REMOTE_BITRATE_ESTIMATOR_ABS_SEND_TIME_H_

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

// 探测包信息结构
// 用于存储单个探测包的发送时间、接收时间和大小
struct Probe {
  Probe(int64_t send_time_ms, int64_t recv_time_ms, size_t payload_size)
      : send_time_ms(send_time_ms),
        recv_time_ms(recv_time_ms),
        payload_size(payload_size) {}
  int64_t send_time_ms;  // 发送时间(毫秒)
  int64_t recv_time_ms;  // 接收时间(毫秒)
  size_t payload_size;  // 负载大小(字节)
};

// 探测簇结构
// 将相近的探测包分组,计算平均发送/接收速率
struct Cluster {
  Cluster()
      : send_mean_ms(0.0f),
        recv_mean_ms(0.0f),
        mean_size(0),
        count(0),
        num_above_min_delta(0) {}

  int GetSendBitrateBps() const {  // 计算发送码率(比特/秒)
    RTC_CHECK_GT(send_mean_ms, 0.0f);
    return mean_size * 8 * 1000 / send_mean_ms;
  }

  int GetRecvBitrateBps() const {  // 计算接收码率(比特/秒)
    RTC_CHECK_GT(recv_mean_ms, 0.0f);
    return mean_size * 8 * 1000 / recv_mean_ms;
  }

  float send_mean_ms;  // 平均发送间隔(毫秒)
  float recv_mean_ms;  // 平均接收间隔(毫秒)
  // TODO(holmer): Add some variance metric as well?
  size_t mean_size;  // 平均包大小(字节)
  int count;  // 簇内包数
  int num_above_min_delta;  // 超过最小delta的包数
};

// 基于绝对发送时间的远程带宽估计器
// 继承自RemoteBitrateEstimator,使用abs-send-time扩展字段进行带宽估计
class RemoteBitrateEstimatorAbsSendTime : public RemoteBitrateEstimator {
 public:
  explicit RemoteBitrateEstimatorAbsSendTime(RemoteBitrateObserver* observer);
  virtual ~RemoteBitrateEstimatorAbsSendTime() {}

  // 处理包反馈向量(来自发送端的TransportFeedback机制)
  void IncomingPacketFeedbackVector(
      const std::vector<PacketInfo>& packet_feedback_vector) override;

  // 处理单个到达的RTP包
  // 参数: arrival_time_ms-到达时间, payload_size-负载大小, header-RTP头部
  void IncomingPacket(int64_t arrival_time_ms,
                      size_t payload_size,
                      const RTPHeader& header) override;
  // 处理函数-由模块线程定期调用(至少每隔2秒调用一次以正确处理流超时)
  // This class relies on Process() being called periodically (at least once
  // every other second) for streams to be timed out properly. Therefore it
  // shouldn't be detached from the ProcessThread except if it's about to be
  // deleted.
  void Process() override;
  // 返回距离下次处理的毫秒数
  int64_t TimeUntilNextProcess() override;
  // 更新RTT估计值(来自CallStats)
  void OnRttUpdate(int64_t avg_rtt_ms, int64_t max_rtt_ms) override;
  // 移除指定SSRC的流数据
  void RemoveStream(uint32_t ssrc) override;
  // 获取最新的带宽估计
  // 返回: 是否有有效估计, ssrcs-当前接收流列表, bitrate_bps-估计码率
  bool LatestEstimate(std::vector<uint32_t>* ssrcs,
                      uint32_t* bitrate_bps) const override;
  // 设置最小码率下限
  void SetMinBitrate(int min_bitrate_bps) override;

 private:
  typedef std::map<uint32_t, int64_t> Ssrcs;
  enum class ProbeResult { kBitrateUpdated, kNoUpdate };

  static bool IsWithinClusterBounds(int send_delta_ms,
                                    const Cluster& cluster_aggregate);

  static void AddCluster(std::list<Cluster>* clusters, Cluster* cluster);

  void IncomingPacketInfo(int64_t arrival_time_ms,
                          uint32_t send_time_24bits,
                          size_t payload_size,
                          uint32_t ssrc);

  void ComputeClusters(std::list<Cluster>* clusters) const;

  std::list<Cluster>::const_iterator FindBestProbe(
      const std::list<Cluster>& clusters) const;

  // 处理所有探测簇(返回kBitrateUpdated表示探测更新了估计)
  // Returns true if a probe which changed the estimate was detected.
  ProbeResult ProcessClusters(int64_t now_ms) EXCLUSIVE_LOCKS_REQUIRED(&crit_);

  // 判断探测结果是否比当前估计更高
  bool IsBitrateImproving(int probe_bitrate_bps) const
      EXCLUSIVE_LOCKS_REQUIRED(&crit_);

  // 移除超过2秒无数据的SSRC(用于处理流结束)
  void TimeoutStreams(int64_t now_ms) EXCLUSIVE_LOCKS_REQUIRED(&crit_);

  rtc::ThreadChecker network_thread_;  // 网络线程检查器(确保在正确线程调用)
  RemoteBitrateObserver* const observer_;  // 带宽变化观察者
  std::unique_ptr<InterArrival> inter_arrival_;  // 到达间隔计算器
  std::unique_ptr<OveruseEstimator> estimator_;  // 延迟偏移估计器
  OveruseDetector detector_;  // 过度使用检测器
  RateStatistics incoming_bitrate_;  // 进入码率统计
  bool incoming_bitrate_initialized_;  // 进入码率是否已初始化
  std::vector<int> recent_propagation_delta_ms_;  // 最近的传播延迟变化
  std::vector<int64_t> recent_update_time_ms_;  // 最近的更新时间
  std::list<Probe> probes_;  // 探测包列表
  size_t total_probes_received_;  // 已接收探测包总数
  int64_t first_packet_time_ms_;  // 首个包到达时间
  int64_t last_update_ms_;  // 上次更新时间

  rtc::CriticalSection crit_;  // 临界区(保护以下数据)
  Ssrcs ssrcs_ GUARDED_BY(&crit_);  // 活跃的SSRC集合及其最后数据时间
  AimdRateControl remote_rate_ GUARDED_BY(&crit_);  // AIMD速率控制器

  RTC_DISALLOW_IMPLICIT_CONSTRUCTORS(RemoteBitrateEstimatorAbsSendTime);
};

}  // namespace webrtc

#endif  // WEBRTC_MODULES_REMOTE_BITRATE_ESTIMATOR_REMOTE_BITRATE_ESTIMATOR_ABS_SEND_TIME_H_
