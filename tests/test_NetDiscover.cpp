/*
 * LegacyClonk
 *
 * Copyright (c) 2026, The LegacyClonk Team and contributors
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

#include <catch2/catch_test_macros.hpp>

#include <arpa/inet.h>

TEST_CASE("Neighbors are all other hosts of a small network", "[network]")
{
	const auto hosts = C4NetIO::GetNeighborAddresses(0xc0a8b205, 0xffffff00); // 192.168.178.5/24
	CHECK(hosts.size() == 253);
	CHECK(hosts.front() == C4Network2HostAddress{htonl(0xc0a8b201)});
	CHECK(hosts.back() == C4Network2HostAddress{htonl(0xc0a8b2fe)});

	// Large networks: only those near the own address
	CHECK(C4NetIO::GetNeighborAddresses(0x0a010203, 0xff000000).size() == 253);
	// No other hosts
	CHECK(C4NetIO::GetNeighborAddresses(0x0a010203, 0xffffffff).empty());
	CHECK(C4NetIO::GetNeighborAddresses(0x0a010203, 0xfffffffe).empty());
}

TEST_CASE("A search in the local network finds hosts that accept players", "[network]")
{
	if (C4NetIO::GetBroadcastAddresses().empty())
	{
		SKIP("no local network");
	}

	constexpr std::uint16_t port{21114}, refServerPort{21111};
	C4Network2IODiscover host{refServerPort};
	C4Network2IODiscoverClient client;
	REQUIRE(host.Init(port));
	REQUIRE(client.Init(port));

	const auto search = [&]
	{
		client.Clear();
		if (!client.StartDiscovery()) return false;
		for (int i{0}; i < 50 && !client.getDiscoverCount(); ++i)
		{
			host.Execute(10);
			client.Execute(10);
		}
		return client.getDiscoverCount() > 0;
	};

	CHECK_FALSE(search());
	host.SetDiscoverable(true);
	REQUIRE(search());

	C4NetIO::addr_t addr;
	while (client.PopDiscover(addr))
	{
		CHECK(addr.GetPort() == refServerPort);
		CHECK_FALSE(addr.IsNullHost());
		CHECK_FALSE(addr.IsMulticast());
	}
}
