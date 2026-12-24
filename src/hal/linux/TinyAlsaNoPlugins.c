/* TinyALSA looks for sound card plugins with dlopen, which a static program cannot do safely.
 * We only talk to real hardware, so there are none. */
#include "snd_card_plugin.h"

struct snd_node *snd_utils_open_pcm(unsigned int card, unsigned int device) { (void)card; (void)device; return 0; }
struct snd_node *snd_utils_open_mixer(unsigned int card) { (void)card; return 0; }
void snd_utils_close_dev_node(struct snd_node *node) { (void)node; }
enum snd_node_type snd_utils_get_node_type(struct snd_node *node) { (void)node; return SND_NODE_TYPE_HW; }
int snd_utils_get_int(struct snd_node *node, const char *prop, int *val) { (void)node; (void)prop; (void)val; return -1; }
int snd_utils_get_str(struct snd_node *node, const char *prop, char **val) { (void)node; (void)prop; (void)val; return -1; }
