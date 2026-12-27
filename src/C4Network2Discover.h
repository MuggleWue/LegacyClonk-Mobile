/*
 * LegacyClonk
 *
 * Copyright (c) RedWolf Design
 * Copyright (c) 2011-2017, The OpenClonk Team and contributors
 * Copyright (c) 2017-2026, The LegacyClonk Team and contributors
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 *
 * "Clonk" is a registered trademark of Matthes Bender, used with permission.
 * See accompanying file "TRADEMARK" for details.
 *
 * To redistribute this file separately, substitute the full license texts
 * for the above references.
 */

#pragma once

#include "C4NetIO.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>

const int C4NetMaxDiscover = 64;

const StdStrBuf C4NetDiscoveryAddress{"ff02::1"};

// Reaches all devices in the local network: by multicast over IPv6 and by
// broadcast over IPv4. Many Wi-Fi routers handle only one of them well.
// iPhones and iPads may do neither without a special permission from Apple.
// There, every address of the network gets a packet of its own instead.
class C4Network2IODiscoverBase : public C4NetIOSimpleUDP
{
public:
	bool Init(uint16_t iPort = C4NetIO::addr_t::IPPORT_NONE) override;

protected:
	bool SendToLocalNetwork(const void *data, std::size_t size);

private:
	bool SendToEachAddress(const void *data, std::size_t size);

private:
	C4NetIO::addr_t DiscoveryAddr;
	std::uint16_t discoveryPort{0};
	bool multicast{false}, broadcast{false};

	// (the main thread and the network thread send)
	std::atomic<std::chrono::steady_clock::time_point> nextSendToEach{};
	std::atomic_bool sentToEach{false};
	std::atomic_size_t firstAddress{0};
};

class C4Network2IODiscover : public C4Network2IODiscoverBase, private C4NetIO::CBClass
{
public:
	C4Network2IODiscover(std::uint16_t iRefServerPort) : iRefServerPort(iRefServerPort), fEnabled(false)
	{
		C4NetIOSimpleUDP::SetCallback(this);
	}

protected:
	// callbacks (will handle everything here)
	virtual void OnPacket(const class C4NetIOPacket &rPacket, C4NetIO *pNetIO) override;

public:
	void SetDiscoverable(bool fnEnabled) { fEnabled = fnEnabled; }
	bool Announce();

	// StdSchedulerProc
	bool Execute(int maxTime = StdSync::Infinite) override;
	int GetTimeout() override;

private:
	std::uint16_t iRefServerPort;
	std::atomic_bool fEnabled;
	std::chrono::steady_clock::time_point nextAnnounce{};
};

class C4Network2IODiscoverClient : public C4Network2IODiscoverBase, private C4NetIO::CBClass
{
public:
	C4Network2IODiscoverClient() : iDiscoverCount(0)
	{
		C4NetIOSimpleUDP::SetCallback(this);
	}

protected:
	// callbacks (will handle everything here)
	virtual void OnPacket(const class C4NetIOPacket &rPacket, C4NetIO *pNetIO) override;

public:
	int getDiscoverCount() const { return iDiscoverCount; }

	void Clear() { iDiscoverCount = 0; }
	bool StartDiscovery();
	bool PopDiscover(C4NetIO::addr_t &Discover);

private:
	int iDiscoverCount;
	C4NetIO::addr_t Discovers[C4NetMaxDiscover];
};
