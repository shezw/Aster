/* Aster | Trust anchor metadata and peer signature policy | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net.h"
#include "test_memory.h"
#include "tls_internal.h"

static unsigned char *pem(const char *filename,size_t *length)
{
    FILE *f=fopen(filename,"rb");
    CHECK(f && fseek(f,0,SEEK_END)==0);
    long end=ftell(f);CHECK(end>0 && end<65536 && fseek(f,0,SEEK_SET)==0);
    unsigned char *bytes=malloc((size_t)end+1);CHECK(bytes);
    CHECK(fread(bytes,1,(size_t)end,f)==(size_t)end);
    bytes[end]=0;*length=(size_t)end;fclose(f);return bytes;
}

static void check_chain(NetTLS *tls,const char *filename,const char *name,uint32_t expected)
{
    size_t length;unsigned char *bytes=pem(filename,&length);
    mbedtls_x509_crt chain;
    mbedtls_x509_crt_init(&chain);
    CHECK(mbedtls_x509_crt_parse(&chain,bytes,length+1)==0);
    uint32_t flags=0;
    int code=mbedtls_x509_crt_verify(&chain,&tls->ca,NULL,name,&flags,NULL,NULL);
    printf("%s flags=%08x\n",filename,(unsigned)flags);
    if(expected)CHECK(code==MBEDTLS_ERR_X509_CERT_VERIFY_FAILED && (flags&expected)==expected);
    else CHECK(code==0 && flags==0);
    mbedtls_x509_crt_free(&chain);free(bytes);
}

int main(int argc,char **argv)
{
    CHECK(argc==6);
    TestMemory m={0};Aster *a=test_instance(&m);
    OK(aster_posix_network_install(a,NULL,NULL));
    size_t length;unsigned char *root=pem(argv[1],&length);
    AsterTlsConfig config={root,length,ASTER_TLS_CA_PEM};
    OK(aster_tls_configure(a,&config));free(root);
    NetTLS *tls=((NetSystem *)a->network)->tls,*previous=tls_enter(tls);
    unsigned char digest[20];size_t written=0;
    CHECK(psa_hash_compute(PSA_ALG_SHA_1,(const unsigned char *)"a",1,digest,sizeof(digest),&written)
          ==PSA_ERROR_NOT_SUPPORTED);
    check_chain(tls,argv[2],"reader.example",0);
    check_chain(tls,argv[2],"elsewhere.example",MBEDTLS_X509_BADCERT_CN_MISMATCH);
    check_chain(tls,argv[3],"reader.example",MBEDTLS_X509_BADCERT_BAD_MD);
    check_chain(tls,argv[4],"reader.example",MBEDTLS_X509_BADCERT_BAD_MD);
    check_chain(tls,argv[5],"reader.example",MBEDTLS_X509_BADCERT_NOT_TRUSTED);
    tls_leave(previous);OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
    return 0;
}
