#include "flux_expressions.h"
#include <assert.h>
int main(void){
 assert(vf_expression_share_url("https://example.com/gif/1"));
 assert(!vf_expression_share_url("http://example.com/gif/1"));
 assert(!vf_expression_share_url("https://user@example.com/gif/1"));
 assert(!vf_expression_share_url("https://example.com/\ntext"));
 assert(!vf_expression_share_url("https:///gif"));
 return 0;
}
