/*
 *  Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 *
 *  拥塞控制器 (Congestion Controller) - WebRTC网络拥塞控制核心模块
 *
 *  功能概述:
 *  - 协调多个组件: 码率控制器(BitrateController)、远程带宽估计器(RemoteBitrateEstimator)、
 *    平滑发送器(PacedSender)和包路由器(PacketRouter)
 *  - 监测网络状态变化(丢包率、RTT)并估算可用带宽
 *  - 向应用层报告网络状态,以便调整视频编码参数
 *
 *  核心组件交互:
 *  1. 接收来自网络的TransportFeedback(传输反馈)
 *  2. 更新RemoteBitrateEstimator(远程带宽估计器)
 *  3. 结合CallStats的RTT信息进行拥塞检测
 *  4. 计算新的带宽估计值
 *  5. 通过Observer回调通知上层(通常是视频编码器)
 *
 *  带宽估计策略:
 *  - 基于延迟的估计(Delay-Based): 检测包间延迟变化
 *  - 基于丢包的估计(Loss-Based): 根据丢包率调整
 *  - 探测机制(Probing): 发送探测包测量网络容量
 *
 *  主要类:
 *  - CongestionController: 拥塞控制器主类,协调各组件
 *  - Observer: 网络状态变化回调接口
 *  - WrappingBitrateEstimator: 自适应切换带宽估计算法的包装器
 */

#ifndef WEBRTC_MODULES_CONGESTION_CONTROLLER_INCLUDE_CONGESTION_CONTROLLER_H_
#define WEBRTC_MODULES_CONGESTION_CONTROLLER_INCLUDE_CONGESTION_CONTROLLER_H_

#include <memory>

#include "webrtc/base/constructormagic.h"
#include "webrtc/common_types.h"
#include "webrtc/modules/include/module.h"
#include "webrtc/modules/include/module_common_types.h"
#include "webrtc/modules/pacing/packet_router.h"
#include "webrtc/modules/pacing/paced_sender.h"
#include "webrtc/modules/remote_bitrate_estimator/remote_estimator_proxy.h"
#include "webrtc/modules/remote_bitrate_estimator/transport_feedback_adapter.h"

namespace rtc {
struct SentPacket;
}

namespace webrtc {

class BitrateController;
class BitrateObserver;
class Clock;
class ProcessThread;
class RemoteBitrateEstimator;
class RemoteBitrateObserver;
class TransportFeedbackObserver;

// 拥塞控制器类
// 协调带宽估计、码率控制和包发送调度
// 实现了CallStatsObserver接口以接收RTT更新
// 实现了Module接口以支持定时处理
class CongestionController : public CallStatsObserver, public Module {
 public:
  // 网络状态变化观察者接口
  // 当带宽估计发生变化、或发送队列满时，会调用此接口通知观察者
  // 观察者通常是WebRTC的Call层，用于调整视频编码器参数
  //
  // 参数说明:
  // - bitrate_bps: 当前估计的可用带宽(比特每秒)，不包括包头
  // - fraction_loss: 丢包率 (0-255, 0表示无丢包, 255表示100%丢包)
  // - rtt_ms: 往返时延(毫秒)
  class Observer {
   public:
    // 网络状态已变化回调
    // 参数: bitrate_bps-当前估计的可用带宽(比特每秒,不包括包头)
    // fraction_loss-丢包率(0-255), rtt_ms-往返时延(毫秒)
    virtual void OnNetworkChanged(uint32_t bitrate_bps,
                                  uint8_t fraction_loss,  // 0 - 255.
                                  int64_t rtt_ms) = 0;

   protected:
    virtual ~Observer() {}
  };

  // 已废弃的构造函数 - 为了向后兼容保留
  // TODO(perkj): Remove once no other clients use this ctor.
  CongestionController(Clock* clock,
                       BitrateObserver* bitrate_observer,
                       RemoteBitrateObserver* remote_bitrate_observer);

  // 推荐使用的构造函数 - 使用新的Observer接口
  // 参数:
  // - clock: 时钟引用，用于获取当前时间
  // - observer: 网络状态变化观察者
  // - remote_bitrate_observer: 远程带宽估计观察者，接收带宽更新回调
  CongestionController(Clock* clock,
                       Observer* observer,
                       RemoteBitrateObserver* remote_bitrate_observer);

  // 完整构造函数 - 允许注入自定义的PacketRouter和PacedSender
  // 用于更精细的控制或测试场景
  CongestionController(Clock* clock,
                       Observer* observer,
                       RemoteBitrateObserver* remote_bitrate_observer,
                       std::unique_ptr<PacketRouter> packet_router,
                       std::unique_ptr<PacedSender> pacer);
  virtual ~CongestionController();

  // 设置带宽估计的边界值
  // 这些值通常来自WebRTC的信令层或之前的会话信息
  //
  // 参数:
  // - min_bitrate_bps: 最小允许的带宽估计(最低码率)
  // - start_bitrate_bps: 初始带宽估计(起始码率)
  // - max_bitrate_bps: 最大允许的带宽估计(最高码率)
  virtual void SetBweBitrates(int min_bitrate_bps,
                              int start_bitrate_bps,
                              int max_bitrate_bps);

  // 通知拥塞控制器网络状态变化
  // 例如：当检测到网络断开/恢复时调用
  virtual void SignalNetworkState(NetworkState state);

  // 获取码率控制器实例
  // 用于与REMB (Receiver Estimated Max Bitrate) 机制交互
  virtual BitrateController* GetBitrateController() const;

  // 获取远程带宽估计器
  // send_side_bwe: true-使用发送端带宽估计(基于TransportFeedback)
  //                false-使用接收端带宽估计(传统方式)
  virtual RemoteBitrateEstimator* GetRemoteBitrateEstimator(
      bool send_side_bwe);

  // 获取包调度器的队列延迟
  // 返回值: 队列中等待发送的数据包的预计等待时间(毫秒)
  // 用于判断是否应该继续发送数据
  virtual int64_t GetPacerQueuingDelayMs() const;

  // 获取平滑发送器指针
  virtual PacedSender* pacer() { return pacer_.get(); }
  // 获取包路由器指针(负责将RTCP反馈包和构造的包发送到网络)
  virtual PacketRouter* packet_router() { return packet_router_.get(); }

  // 获取传输反馈观察者
  // 用于向对端发送TransportFeedback消息
  virtual TransportFeedbackObserver* GetTransportFeedbackObserver();

  // 设置由发送端编码器设置施加的码率限制
  // 这些限制来自视频编码器的实际能力
  //
  // 参数:
  // - min_send_bitrate_bps: 所有发送流所需的最小总码率
  //   这是PacedSender将使用的最小码率
  //   注意：即使低于此值，CongestionController::OnNetworkChanged仍可能被调用
  // - max_padding_bitrate_bps: 发送流请求的最大填充码率
  //   这可能高于当前网络估计值，用于告诉PacedSender应该最多填充多少
  void SetAllocatedSendBitrateLimits(int min_send_bitrate_bps,
                                     int max_padding_bitrate_bps);

  // 当数据包被发送时被调用
  // 用于记录发送时间，以便后续计算延迟和带宽
  virtual void OnSentPacket(const rtc::SentPacket& sent_packet);

  // 实现CallStatsObserver - 当RTT更新时被调用
  // 将RTT信息传递给远程带宽估计器和传输反馈适配器
  void OnRttUpdate(int64_t avg_rtt_ms, int64_t max_rtt_ms) override;

  // 实现Module接口 - 返回距离下次处理的时间
  int64_t TimeUntilNextProcess() override;

  // 实现Module接口 - 执行周期性的处理任务
  // 包括处理码率控制器和远程带宽估计器
  void Process() override;

 private:
  // 初始化拥塞控制器的各个组件
  void Init();

  // 检查是否需要触发网络状态变化回调
  // 在码率估计、丢包率或RTT发生显著变化时触发
  void MaybeTriggerOnNetworkChanged();

  // 检查发送队列是否已满
  // 当队列满时，bitrate将报告为0，表示不应发送新数据
  bool IsSendQueueFull() const;

  // 检查网络是否处于断开状态
  bool IsNetworkDown() const;

  // 判断网络参数是否发生了需要报告的变化
  // 只有当变化超过阈值时才通知观察者，避免频繁回调
  bool HasNetworkParametersToReportChanged(uint32_t bitrate_bps,
                                           uint8_t fraction_loss,
                                           int64_t rtt);

  Clock* const clock_;                                      // 时钟引用
  Observer* const observer_;                                 // 网络状态观察者
  const std::unique_ptr<PacketRouter> packet_router_;        // 包路由器
  const std::unique_ptr<PacedSender> pacer_;                 // 平滑发送器
  const std::unique_ptr<RemoteBitrateEstimator> remote_bitrate_estimator_;  // 远程带宽估计器
  const std::unique_ptr<BitrateController> bitrate_controller_;             // 码率控制器
  RemoteEstimatorProxy remote_estimator_proxy_;              // 远程估计代理(发送端带宽估计用)
  TransportFeedbackAdapter transport_feedback_adapter_;      // 传输反馈适配器

  int min_bitrate_bps_;                                      // 最小带宽限制

  rtc::CriticalSection critsect_;                            // 线程安全临界区
  // 以下成员变量受critsect_保护
  uint32_t last_reported_bitrate_bps_ GUARDED_BY(critsect_);    // 上次报告的带宽
  uint8_t last_reported_fraction_loss_ GUARDED_BY(critsect_);  // 上次报告的丢包率
  int64_t last_reported_rtt_ GUARDED_BY(critsect_);             // 上次报告的RTT
  NetworkState network_state_ GUARDED_BY(critsect_);            // 当前网络状态

  RTC_DISALLOW_IMPLICIT_CONSTRUCTORS(CongestionController);
};

}  // namespace webrtc

#endif  // WEBRTC_MODULES_CONGESTION_CONTROLLER_INCLUDE_CONGESTION_CONTROLLER_H_
