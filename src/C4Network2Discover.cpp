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

#include "C4Network2Discover.h"

#include <algorithm>
#include <string>

// *** C4Network2IODiscoverBase

//
// Quick discovery guide, originally by Luchs:
//
// All engines in network mode join a multicast group (defined by C4NetDiscoveryAddress) and listen
// for IPv4 broadcasts on the same port.
//
// Engines searching for a game ("client") send a single byte c = 3 to that multicast group and to
// the broadcast address of each network. This happens regularly while on the network list.
//
// Engines hosting a game (when going into the lobby) send a byte c = 4 plus their reference server
// port the same way. Additionally, they listen for the c = 3 bytes and will reply with another
// c = 4, to the network and also directly to the client: Wi-Fi repeats lost packets only if they
// are sent to a single device.
//
// iPhones and iPads neither send nor receive multicasts and broadcasts without a permission that
// Apple gives only on request. They send these bytes to every address in the network instead, which
// the other engines cannot tell from a broadcast. As an iPhone does not hear the search of others
// either, it repeats its c = 4 regularly while it hosts a game.
//
// The client then asks the reference server for the game. The reference tells the version of the
// host, so games of other versions are listed, but cannot be joined.

struct C4Network2IODiscoverReply
{
	char c;
	std::uint16_t Port;
};

#ifdef LC_PLATFORM_IOS
static constexpr bool SendToEach{true};
#else
static constexpr bool SendToEach{false};
#endif
static constexpr std::chrono::seconds SendToEachInterval{10}; // a few hundred tiny packets each time

bool C4Network2IODiscoverBase::Init(const uint16_t iPort)
{
	// Reuse address
	C4NetIOSimpleUDP::SetReUseAddress(true);
	// Regular init (bind to port)
	if (!C4NetIOSimpleUDP::Init(iPort))
		return false;
	discoveryPort = iPort;
	// Join the multicast group, with loopback for other engines on this device
	DiscoveryAddr.SetAddress(C4NetDiscoveryAddress);
	DiscoveryAddr.SetPort(iPort);
	multicast = C4NetIOSimpleUDP::InitBroadcast(&DiscoveryAddr) && C4NetIOSimpleUDP::SetMCLoopback(true);
	broadcast = C4NetIOSimpleUDP::AllowBroadcast();
	// One of them is enough
	if (!multicast && !broadcast)
	{
		// (keeps the error, unlike Close)
		const std::string error{GetError() ? GetError() : ""};
		Close();
		SetError(error.c_str());
		return false;
	}
	ResetError();
	return true;
}

bool C4Network2IODiscoverBase::SendToLocalNetwork(const void *const data, const std::size_t size)
{
	bool sent{multicast && Send(C4NetIOPacket{data, size, false, DiscoveryAddr})};
	// Get the addresses each time, because the device may have changed to another network
	if (broadcast)
	{
		for (const auto &host : GetBroadcastAddresses())
		{
			if (Send(C4NetIOPacket{data, size, false, C4NetIO::addr_t{host, discoveryPort}.AsIPv6()}))
			{
				sent = true;
			}
		}
	}
	if (SendToEach && SendToEachAddress(data, size))
	{
		sent = true;
	}
	return sent;
}

bool C4Network2IODiscoverBase::SendToEachAddress(const void *const data, const std::size_t size)
{
	const auto now = std::chrono::steady_clock::now();
	if (now < nextSendToEach.load()) return sentToEach;

	const auto hosts = GetNeighborAddresses();
	bool sent{false};
	// The system may drop some packets if there are too many at once, so start somewhere else each time
	const std::size_t first{firstAddress += 97};
	for (std::size_t i{0}; i < hosts.size(); ++i)
	{
		if (Send(C4NetIOPacket{data, size, false, C4NetIO::addr_t{hosts[(first + i) % hosts.size()], discoveryPort}.AsIPv6()}))
		{
			sent = true;
		}
	}
	// Without success (no Wi-Fi yet, or the player is still being asked for permission), try again next time
	nextSendToEach = sent ? now + SendToEachInterval : std::chrono::steady_clock::time_point{};
	sentToEach = sent;
	return sent;
}

// *** C4Network2IODiscover

void C4Network2IODiscover::OnPacket(const class C4NetIOPacket &rPacket, C4NetIO *pNetIO)
{
	// discovery?
	if (fEnabled && rPacket.getSize() == 1 && rPacket.getStatus() == 3)
	{
		const C4Network2IODiscoverReply Reply{4, iRefServerPort};
		Send(C4NetIOPacket{&Reply, sizeof(Reply), false, rPacket.getAddr()});
		Announce();
	}
}

bool C4Network2IODiscover::Announce()
{
	// Announce our presence
	const C4Network2IODiscoverReply Reply{4, iRefServerPort};
	return SendToLocalNetwork(&Reply, sizeof(Reply));
}

bool C4Network2IODiscover::Execute(const int maxTime)
{
	if (SendToEach && fEnabled && std::chrono::steady_clock::now() >= nextAnnounce)
	{
		Announce();
		nextAnnounce = std::chrono::steady_clock::now() + SendToEachInterval;
	}
	return C4Network2IODiscoverBase::Execute(maxTime);
}

int C4Network2IODiscover::GetTimeout()
{
	if (!SendToEach) return C4Network2IODiscoverBase::GetTimeout();
	if (!fEnabled) return 1000;

	const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(nextAnnounce - std::chrono::steady_clock::now());
	return static_cast<int>(std::clamp<std::chrono::milliseconds::rep>(remaining.count(), 0, 1000));
}

// *** C4Network2IODiscoverClient

void C4Network2IODiscoverClient::OnPacket(const class C4NetIOPacket &rPacket, C4NetIO *pNetIO)
{
	// discovery?
	if (rPacket.getSize() == sizeof(C4Network2IODiscoverReply) && rPacket.getStatus() == 4)
	{
		// save discovered address (replies can arrive on several interfaces)
		const C4Network2IODiscoverReply *pReply = reinterpret_cast<const C4Network2IODiscoverReply *>(rPacket.getData());
		C4NetIO::addr_t addr{rPacket.getAddr()};
		addr.SetPort(pReply->Port);

		const auto end = Discovers + iDiscoverCount;
		if (iDiscoverCount < C4NetMaxDiscover && std::find(Discovers, end, addr) == end)
		{
			Discovers[iDiscoverCount++] = addr;
		}
	}
}

bool C4Network2IODiscoverClient::StartDiscovery()
{
	// Discovery byte
	const char c{3};
	return SendToLocalNetwork(&c, sizeof(c));
}

bool C4Network2IODiscoverClient::PopDiscover(C4NetIO::addr_t &Discover)
{
	// Discovers left?
	if (!getDiscoverCount())
		return false;
	// Return one
	Discover = Discovers[--iDiscoverCount];
	return true;
}
