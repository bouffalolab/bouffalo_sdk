#ifndef AT_ETH_H
#define AT_ETH_H
int at_eth_ip_get(int argc, const char **argv);
int at_eth_ip_set(int argc, const char **argv);
int at_eth_mac_get(int argc, const char **argv);
int at_eth_mac_set(int argc, const char **argv);
int at_eth_dhcp_set(int enabled);
void at_eth_config_load(void);
void at_eth_config_clear(void);
#endif
