// Software UserAuth Trusted Application (TA) for HarmonyOS 7.0.0.130+ (Mate 90 / CMS-AL20),
// where libuserauthservice.z.so calls libteec.so directly instead of going through user_auth_host.
// Wraps OpenHarmony's drivers_peripheral/user_auth/hdi_service C core under msh_uata_invoke().
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "adaptor_algorithm.h"
#include "adaptor_time.h"
#include "buffer.h"
#include "coauth.h"
#include "coauth_funcs.h"
#include "context_manager.h"
#include "defines.h"
#include "ed25519_key.h"
#include "enroll_specification_check.h"
#include "hilog/log.h"
#include "idm_common.h"
#include "idm_database.h"
#include "idm_session.h"
#include "pool.h"
#include "udid_manager.h"
#include "user_auth_funcs.h"
#include "user_idm_funcs.h"
#include "user_sign_centre.h"

#define LOGI(...) HiLogPrint(LOG_CORE, LOG_INFO, 0xD002400, "msh_uata", __VA_ARGS__)
#define LOGE(...) HiLogPrint(LOG_CORE, LOG_ERROR, 0xD002400, "msh_uata", __VA_ARGS__)
#define EXPORT __attribute__((visibility("default")))

enum {
    TA_CMD_INIT = 1,
    TA_CMD_ADD_EXECUTOR = 2,
    TA_CMD_DELETE_EXECUTOR = 3,
    TA_CMD_OPEN_SESSION = 4,
    TA_CMD_CLOSE_SESSION = 5,
    TA_CMD_UPDATE_ENROLLMENT_RESULT = 6,
    TA_CMD_CANCEL_ENROLLMENT = 7,
    TA_CMD_DELETE_CREDENTIAL = 8,
    TA_CMD_GET_CREDENTIAL = 9,
    TA_CMD_GET_USER_INFO = 10,
    TA_CMD_DELETE_USER = 11,
    TA_CMD_ENFORCE_DELETE_USER = 12,
    TA_CMD_UPDATE_AUTHENTICATION_RESULT = 13,
    TA_CMD_CANCEL_AUTHENTICATION = 14,
    TA_CMD_GET_AVAILABLE_STATUS = 15,
    TA_CMD_GET_VALID_SOLUTION = 16,
    TA_CMD_BEGIN_AUTHENTICATION = 17,
    TA_CMD_BEGIN_ENROLLMENT = 18,
    TA_CMD_GET_ALL_EXT_USER_INFO = 20,
    TA_CMD_GET_ENROLLED_STATE = 21,
    TA_CMD_CHECK_REUSE_UNLOCK_RESULT = 22,
    TA_CMD_PREPARE_REMOTE_AUTH = 24,
    TA_CMD_GET_LOCAL_SCHEDULE_FROM_MSG = 25,
    TA_CMD_GET_SIGNED_EXECUTOR_INFO = 26,
    TA_CMD_GET_AUTH_RESULT_FROM_MSG = 27,
    TA_CMD_SET_GLOBAL_CONFIG_PARAM = 28,
    TA_CMD_GET_CREDENTIAL_BY_ID = 29,
    TA_CMD_VERIFY_AUTH_TOKEN = 30,
    TA_CMD_UPDATE_ABANDON_RESULT = 31,
    TA_CMD_CLEAR_UNAVAILABLE_CREDENTIAL = 32,
    TA_CMD_DELETE_SUB_PROFILE = 33,
};

typedef struct {
    uint8_t data[1024];
    uint32_t len;
} TaBytes1024;
_Static_assert(sizeof(TaBytes1024) == 1028, "TaBytes1024");

typedef struct {
    uint64_t credentialId;
    uint64_t executorIndex;
    uint64_t templateId;
    uint32_t authType;
    uint32_t executorMatcher;
    uint32_t executorSensorHint;
    uint32_t capabilityLevel;
    uint8_t isAbandoned;
    uint8_t pad[7];
    int64_t validPeriod;
    uint8_t pad2[8];
} TaCredentialInfo;
_Static_assert(sizeof(TaCredentialInfo) == 64, "TaCredentialInfo");

typedef struct {
    TaCredentialInfo creds[40];
    uint32_t count;
    uint32_t pad;
} TaCredentialListOut;
_Static_assert(sizeof(TaCredentialListOut) == 2568, "TaCredentialListOut");

typedef struct {
    uint32_t authType;
    uint32_t pad;
    uint64_t enrolledId;
} TaEnrolledInfo;
_Static_assert(sizeof(TaEnrolledInfo) == 16, "TaEnrolledInfo");

typedef struct {
    uint64_t secureUid;
    uint32_t pinSubType;
    uint32_t pad;
    TaEnrolledInfo enrolled[10];
    uint32_t enrolledNum;
    uint32_t pad2;
} TaUserInfoOut;
_Static_assert(sizeof(TaUserInfoOut) == 184, "TaUserInfoOut");

typedef struct {
    int32_t userId;
    uint32_t userType;
    uint64_t secureUid;
    uint32_t pinSubType;
    uint32_t pad;
    TaEnrolledInfo enrolled[10];
    uint32_t enrolledNum;
    uint32_t pad2;
} TaExtUserInfo;
_Static_assert(sizeof(TaExtUserInfo) == 192, "TaExtUserInfo");

typedef struct {
    TaExtUserInfo users[32];
    uint32_t count;
    uint32_t pad;
} TaAllExtUserInfoOut;
_Static_assert(sizeof(TaAllExtUserInfoOut) == 6152, "TaAllExtUserInfoOut");

typedef struct {
    uint64_t scheduleId;
    uint64_t templateIds[40];
    uint32_t templateIdNum;
    uint32_t pad0;
    uint32_t authType;
    uint32_t executorMatcher;
    uint32_t scheduleMode;
    uint32_t pad1;
    uint64_t executorIndexes[2];
    uint32_t executorSize;
    uint32_t pad2;
    TaBytes1024 messages[2];
    uint32_t messageNum;
    uint32_t pad3;
} TaScheduleInfo;
_Static_assert(sizeof(TaScheduleInfo) == 2440, "TaScheduleInfo");

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static bool g_inited = false;

static void ensure_db_dir(void) {
    mkdir("/data/chipset", 0755);
    mkdir("/data/chipset/el1", 0755);
    mkdir("/data/chipset/el1/public", 0755);
    mkdir("/data/chipset/el1/public/userauth", 0700);
}

static int32_t core_init(void) {
    if (g_inited) return RESULT_SUCCESS;
    ensure_db_dir();
    if (InitUserAuthContextList() != RESULT_SUCCESS ||
        InitResourcePool() != RESULT_SUCCESS ||
        InitUserInfoList() != RESULT_SUCCESS ||
        InitCoAuth() != RESULT_SUCCESS ||
        GenerateKeyPair() != RESULT_SUCCESS) {
        DestoryUserAuthContextList();
        DestoryCoAuth();
        DestroyUserInfoList();
        DestroyResourcePool();
        DestoryEd25519KeyPair();
        return RESULT_UNKNOWN;
    }
    g_inited = true;
    return RESULT_SUCCESS;
}

static void fill_ta_cred(const CredentialInfoHal *src, TaCredentialInfo *dst) {
    memset(dst, 0, sizeof(*dst));
    dst->credentialId = src->credentialId;
    dst->executorIndex = QueryCredentialExecutorIndex(src->authType, src->executorSensorHint);
    dst->templateId = src->templateId;
    dst->authType = src->authType;
    dst->executorMatcher = src->executorMatcher;
    dst->executorSensorHint = src->executorSensorHint;
    dst->capabilityLevel = src->capabilityLevel;
    dst->isAbandoned = src->isAbandoned ? 1 : 0;
    dst->validPeriod = CalcCredentialValidPeriod(src);
}

static void fill_cred_list(LinkedList *creds, TaCredentialListOut *out) {
    memset(out, 0, sizeof(*out));
    if (!creds) return;
    LinkedListNode *node = creds->head;
    while (node != NULL && out->count < 40) {
        if (node->data != NULL) {
            fill_ta_cred((const CredentialInfoHal *)node->data, &out->creds[out->count++]);
        }
        node = node->next;
    }
}

static void fill_schedule(const CoAuthSchedule *src, TaScheduleInfo *dst) {
    memset(dst, 0, sizeof(*dst));
    dst->scheduleId = src->scheduleId;
    uint32_t tnum = src->templateIds.len;
    if (tnum > 40) tnum = 40;
    for (uint32_t i = 0; i < tnum; i++) {
        dst->templateIds[i] = src->templateIds.data[i];
    }
    dst->templateIdNum = tnum;
    dst->authType = src->authType;
    dst->executorMatcher = src->executorSize > 0 ? src->executors[0].executorMatcher : 0;
    dst->scheduleMode = src->scheduleMode;
    uint32_t esize = src->executorSize;
    if (esize > 2) esize = 2;
    for (uint32_t i = 0; i < esize; i++) {
        dst->executorIndexes[i] = src->executors[i].executorIndex;
    }
    dst->executorSize = esize;
}

static Buffer *buf_from_bytes(const TaBytes1024 *b) {
    if (!b || b->len == 0 || b->len > sizeof(b->data)) return NULL;
    return CreateBufferByData(b->data, b->len);
}

EXPORT int32_t msh_uata_invoke(uint32_t cmd, const void *in, uint32_t in_len,
                               void *out, uint32_t out_len,
                               void *trace, uint32_t trace_len) {
    pthread_mutex_lock(&g_lock);
    if (out && out_len) memset(out, 0, out_len);
    if (trace && trace_len) memset(trace, 0, trace_len);

    int32_t res = RESULT_SUCCESS;
    if (cmd != TA_CMD_INIT && !g_inited) {
        res = core_init();
        if (res != RESULT_SUCCESS) goto done;
    }

    switch (cmd) {
    case TA_CMD_INIT: {
        if (!in || in_len < UDID_LEN) { res = RESULT_BAD_PARAM; break; }
        char udid[UDID_LEN + 1];
        memcpy(udid, in, UDID_LEN);
        udid[UDID_LEN] = 0;
        SetLocalUdid(udid);
        if (g_inited) {
            DestoryUserAuthContextList();
            DestoryCoAuth();
            DestroyUserInfoList();
            DestroyResourcePool();
            DestoryEd25519KeyPair();
            g_inited = false;
        }
        res = core_init();
        break;
    }

    case TA_CMD_ADD_EXECUTOR: {
        if (!in || in_len < 120 || !out || out_len < 1648) { res = RESULT_BAD_PARAM; break; }
        const uint32_t *u = (const uint32_t *)in;
        ExecutorInfoHal info;
        memset(&info, 0, sizeof(info));
        info.authType = u[0];
        info.executorRole = u[1];
        info.executorSensorHint = u[2];
        info.executorMatcher = u[3];
        info.esl = u[4];
        info.maxTemplateAcl = u[5];
        memcpy(info.pubKey, (const uint8_t *)in + 24, PUBLIC_KEY_LEN);
        memcpy(info.deviceUdid, (const uint8_t *)in + 56, UDID_LEN);
        uint64_t execIdx = 0;
        res = RegisterExecutor(&info, &execIdx);
        if (res == RESULT_SUCCESS) {
            memcpy(out, &execIdx, sizeof(execIdx));
            const Buffer *pub = GetPubKey();
            if (pub && pub->buf && pub->contentSize <= PUBLIC_KEY_LEN) {
                memcpy((uint8_t *)out + 8, pub->buf, pub->contentSize);
            }
            CredentialCondition cond;
            memset(&cond, 0, sizeof(cond));
            SetCredentialConditionAuthType(&cond, info.authType);
            SetCredentialConditionExecutorMatcher(&cond, info.executorMatcher);
            SetCredentialConditionExecutorSensorHint(&cond, info.executorSensorHint);
            LinkedList *creds = QueryCredentialLimit(&cond);
            if (creds) {
                uint32_t cnt = 0;
                uint64_t *tids = (uint64_t *)((uint8_t *)out + 40);
                LinkedListNode *n = creds->head;
                while (n && cnt < 200) {
                    if (n->data) tids[cnt++] = ((CredentialInfoHal *)n->data)->templateId;
                    n = n->next;
                }
                memcpy((uint8_t *)out + 1640, &cnt, sizeof(cnt));
                DestroyLinkedList(creds);
            }
        }
        break;
    }

    case TA_CMD_DELETE_EXECUTOR: {
        if (!in || in_len < 8) { res = RESULT_BAD_PARAM; break; }
        uint64_t idx = 0;
        memcpy(&idx, in, sizeof(idx));
        res = UnRegisterExecutor(idx);
        break;
    }

    case TA_CMD_OPEN_SESSION: {
        if (!in || in_len < 4 || !out || out_len < CHALLENGE_LEN) { res = RESULT_BAD_PARAM; break; }
        int32_t userId = 0;
        memcpy(&userId, in, sizeof(userId));
        res = OpenEditSession(userId, (uint8_t *)out, CHALLENGE_LEN);
        break;
    }

    case TA_CMD_CLOSE_SESSION: {
        res = CloseEditSession();
        break;
    }

    case TA_CMD_CANCEL_ENROLLMENT: {
        res = CloseEditSession();
        break;
    }

    case TA_CMD_GET_CREDENTIAL: {
        if (!in || in_len < 8 || !out || out_len < sizeof(TaCredentialListOut)) { res = RESULT_BAD_PARAM; break; }
        int32_t userId = 0;
        uint32_t authType = 0;
        memcpy(&userId, in, 4);
        memcpy(&authType, (const uint8_t *)in + 4, 4);
        LinkedList *creds = NULL;
        res = QueryCredentialFunc(userId, authType, &creds);
        if (res == RESULT_SUCCESS && creds) {
            fill_cred_list(creds, (TaCredentialListOut *)out);
            DestroyLinkedList(creds);
        }
        break;
    }

    case TA_CMD_GET_CREDENTIAL_BY_ID: {
        if (!in || in_len < 8 || !out || out_len < sizeof(TaCredentialInfo)) { res = RESULT_BAD_PARAM; break; }
        uint64_t credId = 0;
        memcpy(&credId, in, 8);
        LinkedList *creds = NULL;
        res = QueryCredentialByIdFunc(credId, &creds);
        if (res == RESULT_SUCCESS && creds) {
            if (creds->head && creds->head->data) {
                fill_ta_cred((const CredentialInfoHal *)creds->head->data, (TaCredentialInfo *)out);
            } else {
                res = RESULT_NOT_FOUND;
            }
            DestroyLinkedList(creds);
        }
        break;
    }

    case TA_CMD_GET_USER_INFO: {
        if (!in || in_len < 4 || !out || out_len < sizeof(TaUserInfoOut)) { res = RESULT_BAD_PARAM; break; }
        int32_t userId = 0;
        memcpy(&userId, in, 4);
        uint64_t secUid = 0, pinSubType = 0;
        EnrolledInfoHal *infos = NULL;
        uint32_t num = 0;
        res = GetUserInfoFunc(userId, &secUid, &pinSubType, &infos, &num);
        if (res == RESULT_SUCCESS) {
            TaUserInfoOut *uout = (TaUserInfoOut *)out;
            uout->secureUid = secUid;
            uout->pinSubType = (uint32_t)pinSubType;
            uint32_t n = num > 10 ? 10 : num;
            uout->enrolledNum = n;
            for (uint32_t i = 0; i < n; i++) {
                uout->enrolled[i].authType = infos[i].authType;
                uout->enrolled[i].enrolledId = infos[i].enrolledId;
            }
            free(infos);
        }
        break;
    }

    case TA_CMD_GET_ALL_EXT_USER_INFO: {
        if (!out || out_len < sizeof(TaAllExtUserInfoOut)) { res = RESULT_BAD_PARAM; break; }
        UserInfoResult halInfos[MAX_USER];
        memset(halInfos, 0, sizeof(halInfos));
        uint32_t count = 0;
        res = QueryAllExtUserInfoFunc(halInfos, MAX_USER, &count);
        if (res == RESULT_SUCCESS) {
            TaAllExtUserInfoOut *aout = (TaAllExtUserInfoOut *)out;
            uint32_t n = count > 32 ? 32 : count;
            aout->count = n;
            for (uint32_t i = 0; i < n; i++) {
                aout->users[i].userId = halInfos[i].userId;
                aout->users[i].secureUid = halInfos[i].secUid;
                aout->users[i].pinSubType = halInfos[i].pinSubType;
                uint32_t en = halInfos[i].enrollNum > 10 ? 10 : halInfos[i].enrollNum;
                aout->users[i].enrolledNum = en;
                for (uint32_t j = 0; j < en; j++) {
                    aout->users[i].enrolled[j].authType = halInfos[i].enrolledInfo[j].authType;
                    aout->users[i].enrolled[j].enrolledId = halInfos[i].enrolledInfo[j].enrolledId;
                }
            }
        }
        break;
    }

    case TA_CMD_GET_ENROLLED_STATE: {
        if (!in || in_len < 8 || !out || out_len < 16) { res = RESULT_BAD_PARAM; break; }
        int32_t userId = 0;
        uint32_t authType = 0;
        memcpy(&userId, in, 4);
        memcpy(&authType, (const uint8_t *)in + 4, 4);
        EnrolledStateHal st;
        memset(&st, 0, sizeof(st));
        res = GetEnrolledStateFunc(userId, authType, &st);
        if (res == RESULT_SUCCESS) {
            memcpy(out, &st.credentialDigest, 8);
            memcpy((uint8_t *)out + 8, &st.credentialCount, 2);
        }
        break;
    }

    case TA_CMD_GET_AVAILABLE_STATUS: {
        if (!in || in_len < 12) { res = RESULT_BAD_PARAM; break; }
        int32_t userId = 0, authType = 0;
        uint32_t atl = 0;
        memcpy(&userId, in, 4);
        memcpy(&authType, (const uint8_t *)in + 4, 4);
        memcpy(&atl, (const uint8_t *)in + 8, 4);
        res = GetAvailableStatusFunc(userId, authType, atl);
        break;
    }

    case TA_CMD_GET_VALID_SOLUTION: {
        if (!in || in_len < 52 || !out || out_len < 44) { res = RESULT_BAD_PARAM; break; }
        int32_t userId = 0;
        uint32_t atl = 0, cnt = 0;
        memcpy(&userId, in, 4);
        memcpy(&atl, (const uint8_t *)in + 4, 4);
        const uint32_t *types = (const uint32_t *)((const uint8_t *)in + 8);
        memcpy(&cnt, (const uint8_t *)in + 48, 4);
        if (cnt > 10) cnt = 10;
        uint32_t *valid = (uint32_t *)out;
        uint32_t vcnt = 0;
        for (uint32_t i = 0; i < cnt; i++) {
            if (GetAvailableStatusFunc(userId, (int32_t)types[i], atl) == RESULT_SUCCESS) {
                valid[vcnt++] = types[i];
            }
        }
        memcpy((uint8_t *)out + 40, &vcnt, 4);
        res = vcnt > 0 ? RESULT_SUCCESS : RESULT_TRUST_LEVEL_NOT_SUPPORT;
        break;
    }

    case TA_CMD_BEGIN_AUTHENTICATION: {
        if (!in || in_len < 472 || !out || out_len < sizeof(TaScheduleInfo) * 2 + 8) { res = RESULT_BAD_PARAM; break; }
        AuthParamHal param;
        memset(&param, 0, sizeof(param));
        memcpy(&param.contextId, (const uint8_t *)in + 0, 8);
        memcpy(&param.userId, (const uint8_t *)in + 8, 4);
        memcpy(&param.authType, (const uint8_t *)in + 12, 4);
        memcpy(&param.authTrustLevel, (const uint8_t *)in + 16, 4);
        memcpy(&param.executorSensorHint, (const uint8_t *)in + 20, 4);
        memcpy(param.challenge, (const uint8_t *)in + 24, CHALLENGE_LEN);
        LinkedList *scheds = NULL;
        res = GenerateSolutionFunc(param, &scheds);
        if (res == RESULT_SUCCESS && scheds) {
            uint32_t cnt = 0;
            LinkedListNode *n = scheds->head;
            while (n && cnt < 2) {
                if (n->data) {
                    fill_schedule((const CoAuthSchedule *)n->data, (TaScheduleInfo *)out + cnt);
                    cnt++;
                }
                n = n->next;
            }
            memcpy((uint8_t *)out + sizeof(TaScheduleInfo) * 2, &cnt, 4);
            DestroyLinkedList(scheds);
        }
        break;
    }

    case TA_CMD_UPDATE_AUTHENTICATION_RESULT: {
        if (!in || in_len < 1040 || !out || out_len < 7480) { res = RESULT_BAD_PARAM; break; }
        uint64_t ctxId = 0;
        memcpy(&ctxId, in, 8);
        Buffer *sr = buf_from_bytes((const TaBytes1024 *)((const uint8_t *)in + 12));
        if (!sr) { res = RESULT_BAD_PARAM; break; }
        UserAuthTokenHal token;
        AuthResult authRes;
        memset(&token, 0, sizeof(token));
        memset(&authRes, 0, sizeof(authRes));
        res = RequestAuthResultFunc(ctxId, sr, &token, &authRes);
        DestoryBuffer(sr);
        memcpy((uint8_t *)out + 0, &authRes.result, 4);
        memcpy((uint8_t *)out + 4, &authRes.freezingTime, 4);
        memcpy((uint8_t *)out + 8, &authRes.remainTimes, 4);
        uint32_t tokLen = (res == RESULT_SUCCESS && authRes.result == RESULT_SUCCESS) ? sizeof(token) : 0;
        if (tokLen) memcpy((uint8_t *)out + 16, &token, tokLen);
        memcpy((uint8_t *)out + 6376 - 48, &tokLen, 4); // token len field checked at [sp+6376] -> out+6328
        DestroyAuthResult(&authRes);
        break;
    }

    case TA_CMD_CANCEL_AUTHENTICATION: {
        if (!in || in_len < 8) { res = RESULT_BAD_PARAM; break; }
        uint64_t ctxId = 0;
        memcpy(&ctxId, in, 8);
        res = DestroyContextbyId(ctxId);
        break;
    }

    case TA_CMD_BEGIN_ENROLLMENT: {
        if (!in || in_len < 2080 || !out || out_len < sizeof(TaScheduleInfo)) { res = RESULT_BAD_PARAM; break; }
        PermissionCheckParam param;
        memset(&param, 0, sizeof(param));
        memcpy(&param.userId, (const uint8_t *)in + 0, 4);
        memcpy(&param.authType, (const uint8_t *)in + 4, 4);
        memcpy(&param.executorSensorHint, (const uint8_t *)in + 8, 4);
        memcpy(&param.userType, (const uint8_t *)in + 12, 4);
        uint32_t tokLen = 0;
        memcpy(&tokLen, (const uint8_t *)in + 16 + 1024, 4);
        if (tokLen == sizeof(param.token)) {
            memcpy(param.token, (const uint8_t *)in + 16, tokLen);
        }
        bool isUpdate = CheckUpdatePermission(&param) == RESULT_SUCCESS;
        CoAuthSchedule *sched = GenerateCoAuthSchedule(&param, isUpdate ? SCHEDULE_MODE_ENROLL : SCHEDULE_MODE_ENROLL);
        if (!sched) { res = RESULT_GENERAL_ERROR; break; }
        fill_schedule(sched, (TaScheduleInfo *)out);
        DestroyCoAuthSchedule(sched);
        break;
    }

    case TA_CMD_UPDATE_ENROLLMENT_RESULT: {
        if (!in || in_len < 1032 || !out || out_len < 1240) { res = RESULT_BAD_PARAM; break; }
        int32_t userId = 0;
        memcpy(&userId, in, 4);
        Buffer *sr = buf_from_bytes((const TaBytes1024 *)((const uint8_t *)in + 4));
        if (!sr) { res = RESULT_BAD_PARAM; break; }
        uint64_t credId = 0;
        Buffer *rootSecret = NULL, *authToken = NULL;
        res = AddCredentialFunc(userId, sr, &credId, &rootSecret, &authToken);
        DestoryBuffer(sr);
        memcpy(out, &credId, 8);
        if (rootSecret) DestoryBuffer(rootSecret);
        if (authToken) DestoryBuffer(authToken);
        break;
    }

    case TA_CMD_DELETE_CREDENTIAL: {
        if (!in || in_len < 1048 || !out || out_len < 5016) { res = RESULT_BAD_PARAM; break; }
        CredentialDeleteParam param;
        memset(&param, 0, sizeof(param));
        memcpy(&param.userId, in, 4);
        memcpy(&param.credentialId, (const uint8_t *)in + 8, 8);
        uint32_t tokLen = 0;
        memcpy(&tokLen, (const uint8_t *)in + 16 + 1024, 4);
        if (tokLen == sizeof(param.token)) memcpy(param.token, (const uint8_t *)in + 16, tokLen);
        OperateResult opRes;
        memset(&opRes, 0, sizeof(opRes));
        res = DeleteCredentialFunc(param, &opRes);
        if (res == RESULT_SUCCESS) {
            TaCredentialListOut *list = (TaCredentialListOut *)out;
            uint32_t n = opRes.credentialCount > 40 ? 40 : opRes.credentialCount;
            list->count = n;
            for (uint32_t i = 0; i < n; i++) fill_ta_cred(&opRes.credentialInfos[i], &list->creds[i]);
        }
        break;
    }

    case TA_CMD_DELETE_USER:
    case TA_CMD_ENFORCE_DELETE_USER: {
        if (!in || in_len < 4 || !out || out_len < sizeof(TaCredentialListOut)) { res = RESULT_BAD_PARAM; break; }
        int32_t userId = 0;
        memcpy(&userId, in, 4);
        LinkedList *creds = NULL;
        res = DeleteUserInfo(userId, &creds);
        if (res == RESULT_SUCCESS && creds) {
            fill_cred_list(creds, (TaCredentialListOut *)out);
            DestroyLinkedList(creds);
        }
        break;
    }

    case TA_CMD_CHECK_REUSE_UNLOCK_RESULT: {
        if (!in || in_len < 104 || !out || out_len < 1048) { res = RESULT_BAD_PARAM; break; }
        ReuseUnlockParamHal param;
        memset(&param, 0, sizeof(param));
        memcpy(&param.userId, (const uint8_t *)in + 0, 4);
        memcpy(&param.authTrustLevel, (const uint8_t *)in + 4, 4);
        memcpy(param.challenge, (const uint8_t *)in + 8, CHALLENGE_LEN);
        memcpy(&param.reuseUnlockResultDuration, (const uint8_t *)in + 40, 8);
        memcpy(&param.reuseUnlockResultMode, (const uint8_t *)in + 48, 4);
        uint32_t cnt = 0;
        memcpy(&cnt, (const uint8_t *)in + 96, 4);
        if (cnt > MAX_AUTH_TYPE_LEN) cnt = MAX_AUTH_TYPE_LEN;
        param.authTypeSize = cnt;
        memcpy(param.authTypes, (const uint8_t *)in + 52, cnt * 4);
        ReuseUnlockResult reuseRes;
        memset(&reuseRes, 0, sizeof(reuseRes));
        res = CheckReuseUnlockResultFunc(&param, &reuseRes);
        if (res == RESULT_SUCCESS) {
            memcpy(out, &reuseRes.authType, 4);
            memcpy((uint8_t *)out + 4, reuseRes.token, AUTH_TOKEN_LEN);
            uint32_t tlen = AUTH_TOKEN_LEN;
            memcpy((uint8_t *)out + 1028, &tlen, 4);
        }
        break;
    }

    case TA_CMD_SET_GLOBAL_CONFIG_PARAM: {
        if (!in || in_len < 200) { res = RESULT_BAD_PARAM; break; }
        GlobalConfigParamHal param;
        memset(&param, 0, sizeof(param));
        memcpy(&param.type, (const uint8_t *)in + 0, 4);
        memcpy(&param.value, (const uint8_t *)in + 8, 8);
        res = SetGlobalConfigParamFunc(&param);
        break;
    }

    case TA_CMD_VERIFY_AUTH_TOKEN: {
        if (!in || in_len < 1040 || !out || out_len < 296) { res = RESULT_BAD_PARAM; break; }
        uint32_t tokLen = 0;
        memcpy(&tokLen, (const uint8_t *)in + 1024, 4);
        uint64_t dur = 0;
        memcpy(&dur, (const uint8_t *)in + 1032, 8);
        if (tokLen != sizeof(UserAuthTokenHal)) { res = RESULT_VERIFY_TOKEN_FAIL; break; }
        UserAuthTokenPlainHal plain;
        memset(&plain, 0, sizeof(plain));
        res = UserAuthTokenVerify((const UserAuthTokenHal *)in, dur, &plain);
        if (res == RESULT_SUCCESS) {
            memcpy((uint8_t *)out + 0, &plain.tokenDataToEncrypt.userId, 4);
            memcpy((uint8_t *)out + 4, &plain.tokenDataPlain.authType, 4);
            memcpy((uint8_t *)out + 8, plain.tokenDataPlain.challenge, CHALLENGE_LEN);
            memcpy((uint8_t *)out + 40, &plain.tokenDataPlain.time, 8);
            memcpy((uint8_t *)out + 48, &plain.tokenDataPlain.authTrustLevel, 4);
            memcpy((uint8_t *)out + 56, &plain.tokenDataPlain.authMode, 4);
            memcpy((uint8_t *)out + 64, &plain.tokenDataToEncrypt.secureUid, 8);
            memcpy((uint8_t *)out + 72, &plain.tokenDataToEncrypt.enrolledId, 8);
            memcpy((uint8_t *)out + 80, &plain.tokenDataToEncrypt.credentialId, 8);
        }
        break;
    }

    case TA_CMD_CLEAR_UNAVAILABLE_CREDENTIAL:
    case TA_CMD_DELETE_SUB_PROFILE:
    case TA_CMD_UPDATE_ABANDON_RESULT:
    case TA_CMD_PREPARE_REMOTE_AUTH:
        res = RESULT_SUCCESS;
        break;

    case TA_CMD_GET_LOCAL_SCHEDULE_FROM_MSG:
    case TA_CMD_GET_SIGNED_EXECUTOR_INFO:
    case TA_CMD_GET_AUTH_RESULT_FROM_MSG:
        res = RESULT_TYPE_NOT_SUPPORT;
        break;

    default:
        LOGE("unknown cmd %{public}u (in=%{public}u out=%{public}u)", cmd, in_len, out_len);
        res = RESULT_BAD_PARAM;
        break;
    }

done:
    if (trace && trace_len >= 4) {
        memcpy(trace, &res, sizeof(res));
    }
    LOGI("cmd %{public}u -> %{public}d", cmd, res);
    pthread_mutex_unlock(&g_lock);
    return 0;
}
