/* NOT YET */

To implement compatibility, we add a new field to struct net_device
that contains the pending configuration structure. This is dynamically
allocated when needed and freed when committed.
In a way it replaces the wireless_handlers field in there which is now
done by dynamic lookup. No worries. No one is going to have thousands
of wireless devices, and if that changes we can still trivially change
this assumption :)

Commit is done some time after the last parameter was changed
(with each parameter change simply (re-)schedule a timer) or
if explicitly asked for. This is probably not what most people
would expect, but perfectly fine in the WE API.

compatibility mappings:

SIOCSIWAP
  -> if bssid is all-ones: set roaming to kernel, reassociate
  -> if bssid is all-zeroes: set roaming to kernel
  -> otherwise: set roaming to userspace, set bssid

SIOCGIWAP
  -> get association parameters and fill return bssid appropriately

