#!/bin/bash

if [ "$1" == "--help" ] || [ "$1" == "-h" ]; then
	echo "$0, an ugly script to configure and bring up a STA (802.11 station)"
	echo "device for the linux devicescape 802.11 stack."
	echo
	echo "Usage:"
	echo "$0 [ wlan_device  local_ip  wpasupplicant_config ]"
	echo
	echo "Examples:"
	echo "Run with default parameters:  $0"
	echo "Manually define parameters:   $0 wlan0 192.168.1.1 ./wpasupp.conf"
	echo
	echo "Default parameters are:  $0 wlan0 192.168.1.101 /etc/wpa_supplicant.conf"
	exit 1
fi

wlan_dev="$1"
ip_addr="$2"
wpasupp_conf="$3"

if [ -z "$wlan_dev" ]; then
	wlan_dev="wlan0"
fi
if [ -z "$sta_dev" ]; then
	sta_dev="sta0"
fi
if [ -z "$ip_addr" ]; then
	ip_addr="192.168.1.101"
fi
if [ -z "$wpasupp_conf" ]; then
	wpasupp_conf="/etc/wpa_supplicant.conf"
fi

idx=$(echo $wlan_dev | awk '{ gsub("[^0-9]", "", $0); printf($0); }')
if [ -z "$idx" ]; then
	echo "Invalid wlan_device parameter \"$wlan_dev\".  Example: wlan0"
	exit 1
fi
sta_dev="sta$idx"
phy_dev="phy$idx"

function run()
{
	echo "$@"
	$@
	res=$?
	if [ $res -ne 0 ]; then
		echo "FAILED ($res)"
		exit 1
	fi
}

if [ -z "$(grep -e bcm43xx /proc/modules)" ]; then
	echo "ERROR: bcm43xx module not loaded."
	exit 1
fi

killall wpa_supplicant 2>/dev/null
echo -n "$sta_dev" > /sys/class/ieee80211/${phy_dev}/add_iface
if [ $? -ne 0 ]; then
	echo "ERROR: Could not add STA device."
	exit 1
fi
run iwconfig $wlan_dev.11 mode managed
run ifconfig $wlan_dev.11 up

hwaddr="$(ifconfig | grep $wlan_dev.11 | awk '{print $NF}')"
run ifconfig $sta_dev hw ether $hwaddr
run ifconfig $sta_dev $ip_addr
run ifconfig $sta_dev up
run iwconfig $sta_dev mode managed

run wpa_supplicant -B -Dwext -i$sta_dev -c$wpasupp_conf

echo
echo "You may want to set the default route, now:"
echo " route add default gw GATEWAY_IP_ADDRESS"

exit 0
