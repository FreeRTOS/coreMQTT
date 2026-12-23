/*
 * coreMQTT
 * Copyright (C) 2020 Amazon.com, Inc. or its affiliates.  All Rights Reserved.
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

/**
 * @file core_mqtt_utest.c
 * @brief Unit tests for functions in core_mqtt.h.
 */
#include <string.h>
#include <stdbool.h>
#include <stdint.h>

#include "unity.h"

/* Include paths for public enums, structures, and macros. */
#include "mock_core_mqtt_serializer.h"
#include "mock_core_mqtt_serializer_private.h"
#include "mock_core_mqtt_state.h"
#include "core_mqtt_config_defaults.h"

#include "core_mqtt.h"

/* Set network context to double pointer to buffer (uint8_t**). */
struct NetworkContext
{
    uint8_t ** buffer;
};

static MQTTStatus_t validateSubscribeReturn = MQTTSuccess;

/**
 * @brief MQTT client identifier.
 */
#define MQTT_CLIENT_IDENTIFIER              "testclient"

/**
 * @brief A valid starting packet ID per MQTT spec. Start from 1.
 */
#define MQTT_FIRST_VALID_PACKET_ID          ( 1 )

/**
 * @brief A PINGREQ packet is always 2 bytes in size, defined by MQTT 5.0 spec.
 */
#define MQTT_PACKET_PINGREQ_SIZE            ( 2U )

/**
 * @brief A packet type not handled by MQTT_ProcessLoop.
 */
#define MQTT_PACKET_TYPE_INVALID            ( 0U )

/**
 * @brief Number of milliseconds in a second.
 */
#define MQTT_ONE_SECOND_TO_MS               ( 1000U )

/**
 * @brief Length of the MQTT network buffer.
 */
#define MQTT_TEST_BUFFER_LENGTH             ( 128 )

/**
 * @brief Sample keep-alive interval that should be greater than 0.
 */
#define MQTT_SAMPLE_KEEPALIVE_INTERVAL_S    ( 1U )

/**
 * @brief Zero timeout in the process loop implies one iteration.
 */
#define MQTT_NO_TIMEOUT_MS                  ( 0U )

/**
 * @brief Sample length of remaining serialized data.
 */
#define MQTT_SAMPLE_REMAINING_LENGTH        ( 64 )

/**
 * @brief Subtract this value from max value of global entry time
 * for the timer overflow test.
 */
#define MQTT_OVERFLOW_OFFSET                ( 3 )

/**
 * @brief The number of times the "getTime()" function is called
 * within a single iteration of the #MQTT_ProcessLoop.
 *
 * This constant is used for the timer overflow test which checks
 * that the API can support normal behavior even if the timer
 * overflows.
 *
 * @note Currently, there are 6 calls within a single iteration.
 * This can change when the implementation changes which would be
 * caught through unit test failure.
 */
#define MQTT_TIMER_CALLS_PER_ITERATION      ( 6 )

/**
 * @brief Timeout for the timer overflow test.
 */
#define MQTT_TIMER_OVERFLOW_TIMEOUT_MS      ( 10 )

/**
 * @brief A sample network context that we set to NULL.
 */
#define MQTT_SAMPLE_NETWORK_CONTEXT         ( NULL )

/**
 * @brief Sample topic filter to subscribe to.
 */
#define MQTT_SAMPLE_TOPIC_FILTER            "iot"

/**
 * @brief Length of sample topic filter.
 */
#define MQTT_SAMPLE_TOPIC_FILTER_LENGTH     ( sizeof( MQTT_SAMPLE_TOPIC_FILTER ) - 1 )

/**
 * @brief Sample topic filter to subscribe to.
 */
#define MQTT_SAMPLE_TOPIC_FILTER1           "TopicFilter2"

/**
 * @brief Length of sample topic filter.
 */
#define MQTT_SAMPLE_TOPIC_FILTER_LENGTH1    ( sizeof( MQTT_SAMPLE_TOPIC_FILTER1 ) - 1 )

/**
 * @brief Sample topic filter to subscribe to.
 */
#define MQTT_SAMPLE_TOPIC_FILTER2           "SomeTopic"

/**
 * @brief Length of sample topic filter.
 */
#define MQTT_SAMPLE_TOPIC_FILTER_LENGTH2    ( sizeof( MQTT_SAMPLE_TOPIC_FILTER2 ) - 1 )

/**
 * @brief Sample topic filter to subscribe to.
 */
#define MQTT_SAMPLE_TOPIC_FILTER3           "iotTopicFilter"

/**
 * @brief Length of sample topic filter.
 */
#define MQTT_SAMPLE_TOPIC_FILTER_LENGTH3    ( sizeof( MQTT_SAMPLE_TOPIC_FILTER3 ) - 1 )


#define   TEST_TOPIC_ALIAS                  ( 2U )
#define   TEST_MSG_EXPIRY                   ( 100U )
#define   TEST_CONTENT_TYPE_LENGTH          ( 2 )
#define   TEST_CONTENT_TYPE                 ( "ab" )
#define   TEST_RESPONSE_TOPIC_LENGTH        ( 10 )
#define   TEST_RESPONSE_TOPIC               ( "aaaaaaaaaa" )
#define   TEST_CORRELATION_DATA_LENGTH      ( 5 )
#define   TEST_CORRELATION_DATA             ( "abcde" )

/**
 * @brief Return values of mocked calls in MQTT_ProcessLoop(). Used by
 * `expectProcessLoopCalls`
 */
typedef struct ProcessLoopReturns
{
    MQTTStatus_t deserializeStatus;           /**< @brief Status after deserializing incoming packet. */
    MQTTPublishState_t stateAfterDeserialize; /**< @brief Publish state after deserializing incoming packet. */
    MQTTStatus_t updateStateStatus;           /**< @brief Status after updating publish state. */
    MQTTStatus_t serializeStatus;             /**< @brief Status after serializing a publish ack to send. */
    MQTTPublishState_t stateAfterSerialize;   /**< @brief Publish state after serializing an ack to send. */
    MQTTStatus_t processLoopStatus;           /**< @brief Return value of the process loop. */
    bool incomingPublish;                     /**< @brief Whether the incoming packet is a publish. */
    MQTTPublishInfo_t * pPubInfo;             /**< @brief Publish information to be returned by the deserializer. */
    uint32_t timeoutMs;                       /**< @brief The timeout value to call MQTT_ProcessLoop API with. */
    bool willReasonCodeBeSet;                 /**< @brief Will the callback set reason code. */
    bool willSendPropsBeSet;                  /**< @brief Will the callback set the send props. */
} ProcessLoopReturns_t;

/**
 * @brief An opaque structure provided by the library to the #MQTTStorePacketForRetransmit function when using #MQTTStorePacketForRetransmit.
 */
struct MQTTVec
{
    TransportOutVector_t * pVector; /**< Pointer to transport vector. USER SHOULD NOT ACCESS THIS DIRECTLY - IT IS AN INTERNAL DETAIL AND CAN CHANGE. */
    size_t vectorLen;               /**< Length of the transport vector. USER SHOULD NOT ACCESS THIS DIRECTLY - IT IS AN INTERNAL DETAIL AND CAN CHANGE. */
};

/**
 * @brief Time at the beginning of each test. Note that this is not updated with
 * a real clock. Instead, we simply increment this variable.
 */
static uint32_t globalEntryTime = 0;

/**
 * @brief A static buffer used by the MQTT library for storing packet data.
 */
static uint8_t mqttBuffer[ MQTT_TEST_BUFFER_LENGTH ] = { 0 };

/**
 * @brief A static buffer used by the MQTT library for storing publishes for retransmiting purpose.
 */
static uint8_t * publishCopyBuffer = NULL;

/**
 * @brief Size of the publishCopyBuffer array
 */
static size_t publishCopyBufferSize = 0;

/**
 * @brief A flag to indicate whether event callback is called from
 * MQTT_ProcessLoop.
 */
static bool isEventCallbackInvoked = false;
static bool receiveOnce = false;
static MQTTStatus_t modifyIncomingPacketStatus = MQTTSuccess;

static const uint8_t SubscribeHeader[] =
{
    MQTT_PACKET_TYPE_SUBSCRIBE,                  /* Subscribe header. */
    0x10, 0x10,                                  /* Packet Length. */
    ( MQTT_FIRST_VALID_PACKET_ID >> 8 ),
    ( ( MQTT_FIRST_VALID_PACKET_ID ) & 0x00ffU ) /* Packet ID. */
};
static const size_t SubscribeHeaderLength = 5U;

static const uint8_t UnsubscribeHeader[] =
{
    MQTT_PACKET_TYPE_UNSUBSCRIBE,                /* Subscribe header. */
    0x12, 0x15,                                  /* Packet Length. */
    ( MQTT_FIRST_VALID_PACKET_ID >> 8 ),
    ( ( MQTT_FIRST_VALID_PACKET_ID ) & 0x00ffU ) /* Packet ID. */
};
static const size_t UnsubscribeHeaderLength = 5U;


/* ============================   UNITY FIXTURES ============================ */

/* Called before each test method. */
void setUp()
{
    memset( mqttBuffer, 0x0, sizeof( mqttBuffer ) );
    MQTT_State_strerror_IgnoreAndReturn( "DUMMY_MQTT_STATE" );

    globalEntryTime = 0;
}

/* Called after each test method. */
void tearDown()
{
}

/* Called at the beginning of the whole suite. */
void suiteSetUp()
{
    receiveOnce = 0;
}

/* Called at the end of the whole suite. */
int suiteTearDown( int numFailures )
{
    return numFailures;
}

/**
 * @brief Mock successful transport send, and write data into buffer for
 * verification.
 */
static int32_t mockSend( NetworkContext_t * pNetworkContext,
                         const void * pMessage,
                         size_t bytesToSend )
{
    const uint8_t * buffer = ( const uint8_t * ) pMessage;
    /* Treat network context as pointer to buffer for mocking. */
    uint8_t * mockNetwork = *( pNetworkContext->buffer );
    size_t bytesSent = 0;

    while( bytesSent++ < bytesToSend )
    {
        /* Write single byte and advance buffer. */
        *mockNetwork++ = *buffer++;
    }

    /* Move stream by bytes sent. */
    *( pNetworkContext->buffer ) = mockNetwork;

    return bytesToSend;
}

/* ========================================================================== */

/**
 * @brief A mocked timer query function that increments on every call. This
 * guarantees that only a single iteration runs in the ProcessLoop for ease
 * of testing.
 */
static uint32_t getTime( void )
{
    return globalEntryTime++;
}

static int32_t getTimeMockCallLimit = -1;

/**
 * @brief A mocked timer query function that increments on every call. This
 * guarantees that only a single iteration runs in the ProcessLoop for ease
 * of testing. Additionally, this tests whether the number of calls to this
 * function have exceeded than the set limit and asserts.
 */
static uint32_t getTimeMock( void )
{
    TEST_ASSERT_GREATER_THAN_INT32( -1, getTimeMockCallLimit-- );
    return globalEntryTime++;
}

static int32_t getTimeMockBigTimeStepCallLimit = -1;

/**
 * @brief A mocked timer query function that increments by MQTT_SEND_TIMEOUT_MS
 * to simulate the time consumed by a long running high priority task on every
 * call. Additionally, this tests whether the number of calls to this function
 * have exceeded than the set limit and asserts.
 */
static uint32_t getTimeMockBigTimeStep( void )
{
    TEST_ASSERT_GREATER_THAN_INT32( -1, getTimeMockBigTimeStepCallLimit-- );

    globalEntryTime += MQTT_SEND_TIMEOUT_MS;
    return globalEntryTime;
}

/**
 * @brief Mocked MQTT event callback.
 *
 * @param[in] pContext MQTT context pointer.
 * @param[in] pPacketInfo Packet Info pointer for the incoming packet.
 * @param[in] pDeserializedInfo Deserialized information from the incoming packet.
 */
static bool eventCallback( MQTTContext_t * pContext,
                           MQTTPacketInfo_t * pPacketInfo,
                           MQTTDeserializedInfo_t * pDeserializedInfo,
                           MQTTSuccessFailReasonCode_t * pReasonCode,
                           MQTTPropBuilder_t * pSendPropsBuffer,
                           MQTTPropBuilder_t * pGetPropsBuffer )
{
    ( void ) pContext;
    ( void ) pPacketInfo;
    ( void ) pDeserializedInfo;
    ( void ) pReasonCode;
    ( void ) pSendPropsBuffer;
    ( void ) pGetPropsBuffer;

    /* Update the global state to indicate that event callback is invoked. */
    isEventCallbackInvoked = true;

    if( pSendPropsBuffer != NULL )
    {
        pSendPropsBuffer->pBuffer = NULL;
    }

    return true;
}

/**
 * @brief Mocked MQTT event callback.
 *
 * @param[in] pContext MQTT context pointer.
 * @param[in] pPacketInfo Packet Info pointer for the incoming packet.
 * @param[in] pDeserializedInfo Deserialized information from the incoming packet.
 */

MQTTReasonCodeInfo_t GlobalAckInfo;


static bool eventCallback2( MQTTContext_t * pContext,
                            MQTTPacketInfo_t * pPacketInfo,
                            MQTTDeserializedInfo_t * pDeserializedInfo,
                            MQTTSuccessFailReasonCode_t * pReasonCode,
                            MQTTPropBuilder_t * pSendPropsBuffer,
                            MQTTPropBuilder_t * pGetPropsBuffer )
{
    ( void ) pContext;
    ( void ) pPacketInfo;
    ( void ) pDeserializedInfo;
    ( void ) pGetPropsBuffer;


    uint8_t buf[ 13 ];
    buf[ 0 ] = 0x26;
    buf[ 1 ] = 0x00;
    buf[ 2 ] = 0x02;
    buf[ 3 ] = 'a';
    buf[ 4 ] = 'b';
    buf[ 5 ] = 0x00;
    buf[ 6 ] = 0x02;
    buf[ 7 ] = 'c';
    buf[ 8 ] = 'd';
    buf[ 9 ] = 0x1F;
    buf[ 10 ] = 0x00;
    buf[ 11 ] = 0x01;
    buf[ 12 ] = 'e';

    if( pReasonCode != NULL )
    {
        /* test_MQTT_ProcessLoop_handleIncomingPublish_Happy_Path1 */
        *pReasonCode = MQTT_REASON_PUBREC_SUCCESS;
    }

    if( ( pSendPropsBuffer != NULL ) &&
        ( pSendPropsBuffer->pBuffer != NULL ) &&
        ( pSendPropsBuffer->bufferLength >= 13 ) )
    {
        ( void ) memcpy( ( void * ) pSendPropsBuffer->pBuffer, ( const void * ) buf, 13 );
        pSendPropsBuffer->currentIndex = 13;
    }

    isEventCallbackInvoked = true;

    return true;
}

/**
 * @brief Value of pContext->pUserData recorded by eventCallbackUserData.
 */
static void * pUserDataSeenInCallback = NULL;

/**
 * @brief Mocked MQTT event callback that records the application-defined
 * pUserData pointer from the context, and otherwise behaves exactly like
 * eventCallback2.
 */
static bool eventCallbackUserData( MQTTContext_t * pContext,
                                   MQTTPacketInfo_t * pPacketInfo,
                                   MQTTDeserializedInfo_t * pDeserializedInfo,
                                   MQTTSuccessFailReasonCode_t * pReasonCode,
                                   MQTTPropBuilder_t * pSendPropsBuffer,
                                   MQTTPropBuilder_t * pGetPropsBuffer )
{
    pUserDataSeenInCallback = pContext->pUserData;

    return eventCallback2( pContext, pPacketInfo, pDeserializedInfo,
                           pReasonCode, pSendPropsBuffer, pGetPropsBuffer );
}

static bool eventCallback3( MQTTContext_t * pContext,
                            MQTTPacketInfo_t * pPacketInfo,
                            MQTTDeserializedInfo_t * pDeserializedInfo,
                            MQTTSuccessFailReasonCode_t * pReasonCode,
                            MQTTPropBuilder_t * pSendPropsBuffer,
                            MQTTPropBuilder_t * pGetPropsBuffer )
{
    ( void ) pContext;
    ( void ) pPacketInfo;
    ( void ) pDeserializedInfo;
    ( void ) pReasonCode;
    ( void ) pSendPropsBuffer;
    ( void ) pGetPropsBuffer;

    isEventCallbackInvoked = true;

    if( pReasonCode != NULL )
    {
        *pReasonCode = MQTT_REASON_PUBREC_NO_MATCHING_SUBSCRIBERS;
    }

    if( pSendPropsBuffer != NULL )
    {
        pSendPropsBuffer->currentIndex = 0;
    }

    pDeserializedInfo->packetIdentifier = 0;

    return true;
}

static bool eventCallbackInvalidRC( MQTTContext_t * pContext,
                                    MQTTPacketInfo_t * pPacketInfo,
                                    MQTTDeserializedInfo_t * pDeserializedInfo,
                                    MQTTSuccessFailReasonCode_t * pReasonCode,
                                    MQTTPropBuilder_t * pSendPropsBuffer,
                                    MQTTPropBuilder_t * pGetPropsBuffer )
{
    ( void ) pContext;
    ( void ) pPacketInfo;
    ( void ) pDeserializedInfo;
    ( void ) pReasonCode;
    ( void ) pSendPropsBuffer;
    ( void ) pGetPropsBuffer;

    isEventCallbackInvoked = true;

    uint8_t buf[ 13 ];
    buf[ 0 ] = 0x26;
    buf[ 1 ] = 0x00;
    buf[ 2 ] = 0x02;
    buf[ 3 ] = 'a';
    buf[ 4 ] = 'b';
    buf[ 5 ] = 0x00;
    buf[ 6 ] = 0x02;
    buf[ 7 ] = 'c';
    buf[ 8 ] = 'd';
    buf[ 9 ] = 0x1F;
    buf[ 10 ] = 0x00;
    buf[ 11 ] = 0x01;
    buf[ 12 ] = 'e';

    if( pReasonCode != NULL )
    {
        *pReasonCode = MQTT_REASON_SUBACK_GRANTED_QOS1;
    }

    if( ( pSendPropsBuffer != NULL ) &&
        ( pSendPropsBuffer->pBuffer != NULL ) &&
        ( pSendPropsBuffer->bufferLength >= 13 ) )
    {
        ( void ) memcpy( pSendPropsBuffer->pBuffer, buf, 13 );
        pSendPropsBuffer->currentIndex = 13;
    }

    pDeserializedInfo->packetIdentifier = 0;

    return true;
}

/**
 * @brief Mocked MQTT event callback.
 *
 * @param[in] pContext MQTT context pointer.
 * @param[in] pPacketInfo Packet Info pointer for the incoming packet.
 * @param[in] pDeserializedInfo Deserialized information from the incoming packet.\
 * @param[out] pReasonCode Reason code for the event.
 * @param[out] pSendPropsBuffer Buffer to store properties for the outgoing packet.
 * @param[in] pGetPropsBuffer Buffer to get properties for the incoming packet.
 */
static bool eventCallback4( MQTTContext_t * pContext,
                            MQTTPacketInfo_t * pPacketInfo,
                            MQTTDeserializedInfo_t * pDeserializedInfo,
                            MQTTSuccessFailReasonCode_t * pReasonCode,
                            MQTTPropBuilder_t * pSendPropsBuffer,
                            MQTTPropBuilder_t * pGetPropsBuffer )
{
    ( void ) pContext;
    ( void ) pPacketInfo;
    ( void ) pDeserializedInfo;
    ( void ) pGetPropsBuffer;

    /* Update the global state to indicate that event callback is invoked. */
    if( pReasonCode != NULL )
    {
        *pReasonCode = MQTT_REASON_PUBREL_PACKET_IDENTIFIER_NOT_FOUND;
    }

    isEventCallbackInvoked = true;

    if( pSendPropsBuffer != NULL )
    {
        pSendPropsBuffer->currentIndex = 0;
    }

    return true;
}

/**
 * @brief Mocked MQTT event callback that fails with a #MQTTEventCallbackFailed
 *
 * @param[in] pContext MQTT context pointer.
 * @param[in] pPacketInfo Packet Info pointer for the incoming packet.
 * @param[in] pDeserializedInfo Deserialized information from the incoming packet.
 * @param[out] pReasonCode Reason code for the event.
 * @param[out] pSendPropsBuffer Buffer to store properties for the outgoing packet.
 * @param[in] pGetPropsBuffer Buffer to get properties for the incoming packet.
 */
static bool eventCallbackFail( MQTTContext_t * pContext,
                               MQTTPacketInfo_t * pPacketInfo,
                               MQTTDeserializedInfo_t * pDeserializedInfo,
                               MQTTSuccessFailReasonCode_t * pReasonCode,
                               MQTTPropBuilder_t * pSendPropsBuffer,
                               MQTTPropBuilder_t * pGetPropsBuffer )
{
    ( void ) pContext;
    ( void ) pPacketInfo;
    ( void ) pDeserializedInfo;
    ( void ) pReasonCode;
    ( void ) pSendPropsBuffer;
    ( void ) pGetPropsBuffer;
    isEventCallbackInvoked = true;
    return false;
}

static bool eventCallbackRetHugeBuffer( MQTTContext_t * pContext,
                                        MQTTPacketInfo_t * pPacketInfo,
                                        MQTTDeserializedInfo_t * pDeserializedInfo,
                                        MQTTSuccessFailReasonCode_t * pReasonCode,
                                        MQTTPropBuilder_t * pSendPropsBuffer,
                                        MQTTPropBuilder_t * pGetPropsBuffer )
{
    ( void ) pContext;
    ( void ) pPacketInfo;
    ( void ) pDeserializedInfo;
    ( void ) pReasonCode;
    ( void ) pSendPropsBuffer;
    ( void ) pGetPropsBuffer;
    isEventCallbackInvoked = true;
    uint8_t buffer[ 10 ] = { 0 };

    if( ( pSendPropsBuffer != NULL ) &&
        ( pSendPropsBuffer->pBuffer != NULL ) &&
        ( pSendPropsBuffer->bufferLength >= 10 ) )
    {
        memcpy( pSendPropsBuffer->pBuffer, buffer, 10 );

        /* This checks when the props have invalid length without actually allocating a 256MB buffer. */
        pSendPropsBuffer->currentIndex = MQTT_REMAINING_LENGTH_INVALID;
    }

    return true;
}

static bool eventCallbackNopropsNoReason( MQTTContext_t * pContext,
                                          MQTTPacketInfo_t * pPacketInfo,
                                          MQTTDeserializedInfo_t * pDeserializedInfo,
                                          MQTTSuccessFailReasonCode_t * pReasonCode,
                                          MQTTPropBuilder_t * pSendPropsBuffer,
                                          MQTTPropBuilder_t * pGetPropsBuffer )
{
    ( void ) pContext;
    ( void ) pPacketInfo;
    ( void ) pDeserializedInfo;
    ( void ) pReasonCode;
    ( void ) pSendPropsBuffer;
    ( void ) pGetPropsBuffer;
    isEventCallbackInvoked = true;

    if( pSendPropsBuffer != NULL )
    {
        pSendPropsBuffer->currentIndex = 0;
    }

    pDeserializedInfo->packetIdentifier = 0;
    return true;
}

static MQTTContext_t globalMQTTContext;
static MQTTStatus_t MQTT_SerializeAck_SuccessAndSetDisconnect( const MQTTFixedBuffer_t * pFixedBuffer,
                                                               uint8_t packetType,
                                                               uint16_t packetId,
                                                               const MQTTPropBuilder_t * pAckProperties,
                                                               const MQTTSuccessFailReasonCode_t * pReasonCode,
                                                               int numcallbacks )
{
    ( void ) numcallbacks;
    ( void ) pReasonCode;
    ( void ) packetId;
    ( void ) packetType;
    ( void ) pAckProperties;
    ( void ) pFixedBuffer;

    globalMQTTContext.connectStatus = MQTTNotConnected;

    return MQTTSuccess;
}

static MQTTStatus_t MQTT_SerializeAck_SuccessAndSetDisconnPending( const MQTTFixedBuffer_t * pFixedBuffer,
                                                                   uint8_t packetType,
                                                                   uint16_t packetId,
                                                                   const MQTTPropBuilder_t * pAckProperties,
                                                                   const MQTTSuccessFailReasonCode_t * pReasonCode,
                                                                   int numcallbacks )
{
    ( void ) numcallbacks;
    ( void ) pReasonCode;
    ( void ) packetId;
    ( void ) packetType;
    ( void ) pAckProperties;
    ( void ) pFixedBuffer;

    globalMQTTContext.connectStatus = MQTTDisconnectPending;

    return MQTTSuccess;
}

static uint8_t * MQTTV5_SerializeAckFixed_cb( uint8_t * pIndex,
                                              uint8_t packetType,
                                              uint16_t packetId,
                                              uint32_t remainingLength,
                                              MQTTSuccessFailReasonCode_t reasonCode,
                                              int numcallbacks )
{
    ( void ) packetType;
    ( void ) packetId;
    ( void ) remainingLength;
    ( void ) reasonCode;
    ( void ) numcallbacks;

    return pIndex;
}

static MQTTStatus_t decodeSubackPropertyLength_cb( const uint8_t * pIndex,
                                                   uint32_t remainingLength,
                                                   uint32_t * subackPropertyLength,
                                                   int numcallbacks )
{
    ( void ) pIndex;
    ( void ) remainingLength;
    ( void ) numcallbacks;
    *subackPropertyLength = 1U;
    return MQTTSuccess;
}

static MQTTStatus_t initConnectProperties_cb( MQTTConnectionProperties_t * pConnectProperties,
                                              int numcallbacks )
{
    ( void ) numcallbacks;
    pConnectProperties->receiveMax = UINT16_MAX;
    pConnectProperties->maxPacketSize = MQTT_MAX_PACKET_SIZE;
    pConnectProperties->requestProblemInfo = true;
    pConnectProperties->serverReceiveMax = UINT16_MAX;
    pConnectProperties->serverMaxQos = 1U;
    pConnectProperties->serverMaxPacketSize = MQTT_MAX_PACKET_SIZE;
    pConnectProperties->isWildcardAvailable = 1U;
    pConnectProperties->isSubscriptionIdAvailable = 1U;
    pConnectProperties->isSharedAvailable = 1U;
    pConnectProperties->sessionExpiry = 0U;
    pConnectProperties->topicAliasMax = 0U;
    pConnectProperties->requestProblemInfo = true;
    pConnectProperties->requestResponseInfo = false;
    pConnectProperties->retainAvailable = 1U;
    pConnectProperties->serverTopicAliasMax = 0U;
    pConnectProperties->serverKeepAlive = UINT16_MAX;

    return MQTTSuccess;
}


MQTTStatus_t MQTT_SerializeAck_StubSuccess( const MQTTFixedBuffer_t * pFixedBuffer,
                                            uint8_t packetType,
                                            uint16_t packetId )
{
    ( void ) pFixedBuffer;
    ( void ) packetType;
    ( void ) packetId;
    return MQTTSuccess;
}

static uint8_t * MQTTV5_SerializeDisconnectFixed_cb( uint8_t * pIndex,
                                                     const MQTTSuccessFailReasonCode_t * pReasonCode,
                                                     uint32_t remainingLength,
                                                     int numcallbacks )
{
    ( void ) pIndex;
    ( void ) pReasonCode;
    ( void ) remainingLength;
    ( void ) numcallbacks;

    return pIndex;
}

/**
 * @brief Mocked function to retrieve a function while setting the connectStatus to not connected.
 *
 * @param[in] pContext MQTT context pointer.
 * @param[in] packetId Packet ID.
 * @param[out] pSerializedMqttVec Pointer to serialized MQTT vector.
 * @param[out] pSerializedMqttVecLen Length of serialized MQTT vector.
 *
 * @return Returns true.
 */
bool retrieveFunctionNotConnected( MQTTContext_t * pContext,
                                   uint32_t packetId,
                                   uint8_t ** pSerializedMqttVec,
                                   size_t * pSerializedMqttVecLen )
{
    ( void ) packetId;
    ( void ) pSerializedMqttVec;
    ( void ) pSerializedMqttVecLen;
    static uint8_t buf[ 10 ];
    pContext->connectStatus = MQTTNotConnected;
    *pSerializedMqttVec = buf;
    *pSerializedMqttVecLen = 10;

    return true;
}



/**
 * @brief Mocked successful transport writev.
 *
 * @param[in] tcpSocket TCP socket.
 * @param[in] pMessage vectors to send
 * @param[in] bytesToWrite number of vectors
 *
 * @return Number of bytes sent; negative value on error;
 * 0 for timeout or 0 bytes sent.
 */
static int32_t transportWritevSuccess( NetworkContext_t * pNetworkContext,
                                       TransportOutVector_t * pIoVectorIterator,
                                       size_t vectorsToBeSent )
{
    TEST_ASSERT_EQUAL( MQTT_SAMPLE_NETWORK_CONTEXT, pNetworkContext );
    int32_t bytesToWrite = 0;
    size_t i;

    for( i = 0; i < vectorsToBeSent; ++i )
    {
        bytesToWrite += pIoVectorIterator->iov_len;
        pIoVectorIterator++;
    }

    return bytesToWrite;
}

static MQTTStatus_t MQTT_GetDisconnectPacketSize_ExpectReasonMalformed( const MQTTPropBuilder_t * pDisconnectProperties,
                                                                        uint32_t * pRemainingLength,
                                                                        uint32_t * pPacketSize,
                                                                        uint32_t maxPacketSize,
                                                                        const MQTTSuccessFailReasonCode_t * pReasonCode,
                                                                        int numcallbacks )
{
    ( void ) pDisconnectProperties;
    ( void ) maxPacketSize;
    ( void ) numcallbacks;

    TEST_ASSERT_NOT_NULL( pRemainingLength );
    TEST_ASSERT_NOT_NULL( pPacketSize );
    TEST_ASSERT_EQUAL_INT( MQTT_REASON_DISCONNECT_MALFORMED_PACKET, *pReasonCode );

    *pPacketSize = 1U;
    return MQTTSuccess;
}

static uint8_t * serializeDisconnectFixed_cb_OneByte( uint8_t * pIndex,
                                                      const MQTTSuccessFailReasonCode_t * pReasonCode,
                                                      uint32_t remainingLength,
                                                      int numcallbacks )
{
    ( void ) pReasonCode;
    ( void ) remainingLength;
    ( void ) numcallbacks;

    TEST_ASSERT_NOT_NULL( pIndex );
    return &pIndex[ 1 ];
}

static uint8_t * encodeVariableLength_cb_1bytelength( uint8_t * pDestination,
                                                      uint32_t length,
                                                      int callCount )
{
    ( void ) callCount;

    TEST_ASSERT_NOT_NULL( pDestination );

    /* This stub models the single-byte encoding of the real
     * encodeVariableLength. It must write the encoded byte, otherwise callers
     * read uninitialized memory. */
    pDestination[ 0 ] = ( uint8_t ) length;

    return &pDestination[ 1 ];
}

/**
 * @brief Mocked successful publish store function.
 *
 * @param[in] pContext initialised mqtt context.
 * @param[in] packetId packet id
 * @param[in] pIoVec array of transportout vectors
 * @param[in] ioVecCount number of vectors in the array
 *
 * @return true if store is successful else false
 */
static bool publishStoreCallbackSuccess( struct MQTTContext * pContext,
                                         uint32_t packetId,
                                         MQTTVec_t * pMqttVec )
{
    ( void ) pContext;
    ( void ) packetId;
    ( void ) pMqttVec;

    return true;
}

/**
 * @brief Mocked failed publish store function.
 *
 * @param[in] pContext initialised mqtt context.
 * @param[in] packetId packet id
 * @param[in] pIoVec array of transportout vectors
 * @param[in] ioVecCount number of vectors in the array
 *
 * @return true if store is successful else false
 */
static bool publishStoreCallbackFailed( struct MQTTContext * pContext,
                                        uint32_t packetId,
                                        MQTTVec_t * pMqttVec )
{
    ( void ) pContext;
    ( void ) packetId;
    ( void ) pMqttVec;

    return false;
}

/**
 * @brief Mocked successful publish retrieve function.
 *
 * @param[in] pContext initialised mqtt context.
 * @param[in] packetId packet id
 * @param[in] pIoVec array of transportout vectors
 * @param[in] ioVecCount number of vectors in the array
 *
 * @return true if retrieve is successful else false
 */
static bool publishRetrieveCallbackSuccess( struct MQTTContext * pContext,
                                            uint32_t packetId,
                                            uint8_t ** pPacket,
                                            size_t * pPacketSize )
{
    ( void ) pContext;
    ( void ) packetId;

    *pPacket = publishCopyBuffer;
    *pPacketSize = publishCopyBufferSize;

    return true;
}

/**
 * @brief Mocked publish retrieve function. Succeeds once then fails
 *
 * @param[in] pContext initialised mqtt context.
 * @param[in] packetId packet id
 * @param[in] pIoVec array of transportout vectors
 * @param[in] ioVecCount number of vectors in the array
 *
 * @return true if retrieve is successful else false
 */
static bool publishRetrieveCallbackSuccessThenFail( struct MQTTContext * pContext,
                                                    uint32_t packetId,
                                                    uint8_t ** pPacket,
                                                    size_t * pPacketSize )
{
    ( void ) pContext;
    ( void ) packetId;

    bool ret = true;
    static int count = 0;

    *pPacket = publishCopyBuffer;
    *pPacketSize = publishCopyBufferSize;

    if( count != 0 )
    {
        count = 0;
        ret = false;
    }

    count++;

    return ret;
}

/**
 * @brief Mocked failed publish retrieve function.
 *
 * @param[in] pContext initialised mqtt context.
 * @param[in] packetId packet id
 * @param[in] pIoVec array of transportout vectors
 * @param[in] ioVecCount number of vectors in the array
 *
 * @return true if retrieve is successful else false
 */
static bool publishRetrieveCallbackFailed( struct MQTTContext * pContext,
                                           uint32_t packetId,
                                           uint8_t ** pPacket,
                                           size_t * pPacketSize )
{
    ( void ) pContext;
    ( void ) packetId;
    ( void ) pPacket;
    ( void ) pPacketSize;

    return false;
}

/**
 * @brief Mocked publish clear function.
 *
 * @param[in] pContext initialised mqtt context.
 * @param[in] packetId packet id
 *
 * @return true if clear is successful else false
 */
static void publishClearCallback( struct MQTTContext * pContext,
                                  uint32_t packetId )
{
    ( void ) pContext;
    ( void ) packetId;
}

static void verifyEncodedTopicString( TransportOutVector_t * pIoVectorIterator,
                                      char * pTopicFilter,
                                      size_t topicFilterLength,
                                      MQTTQoS_t topicQos,
                                      int32_t * pBytesToWrite )
{
    /* Encoded topic length. */
    uint8_t serializedLength[ 2 ];
    const uint8_t * buffer;
    size_t length;

    serializedLength[ 0 ] = ( uint8_t ) ( topicFilterLength >> 8 );
    serializedLength[ 1 ] = ( uint8_t ) ( topicFilterLength & 0x00ffU );

    buffer = pIoVectorIterator[ 0 ].iov_base;
    length = pIoVectorIterator[ 0 ].iov_len;

    TEST_ASSERT_EQUAL( 2U, length );
    TEST_ASSERT_EQUAL_UINT8_ARRAY( serializedLength, buffer, 2U );
    ( *pBytesToWrite ) += length;

    buffer = pIoVectorIterator[ 1 ].iov_base;
    length = pIoVectorIterator[ 1 ].iov_len;

    /* Encoded topic string. */
    TEST_ASSERT_EQUAL( topicFilterLength, length );
    TEST_ASSERT_EQUAL_UINT8_ARRAY( pTopicFilter, buffer, topicFilterLength );
    ( *pBytesToWrite ) += length;

    buffer = pIoVectorIterator[ 2 ].iov_base;
    length = pIoVectorIterator[ 2 ].iov_len;

    /* Encoded QoS. */
    TEST_ASSERT_EQUAL( 1U, length );
    TEST_ASSERT_EQUAL_UINT8( topicQos, *buffer );
    ( *pBytesToWrite ) += length;
}

static void verifyEncodedTopicStringUnsubscribe( TransportOutVector_t * pIoVectorIterator,
                                                 char * pTopicFilter,
                                                 size_t topicFilterLength,
                                                 int32_t * pBytesToWrite )
{
    /* Encoded topic length. */
    uint8_t serializedLength[ 2 ];
    const uint8_t * buffer;
    size_t length;

    serializedLength[ 0 ] = ( uint8_t ) ( topicFilterLength >> 8 );
    serializedLength[ 1 ] = ( uint8_t ) ( topicFilterLength & 0x00ffU );

    buffer = pIoVectorIterator[ 0 ].iov_base;
    length = pIoVectorIterator[ 0 ].iov_len;

    TEST_ASSERT_EQUAL( 2U, length );
    TEST_ASSERT_EQUAL_UINT8_ARRAY( serializedLength, buffer, 2U );
    ( *pBytesToWrite ) += length;

    buffer = pIoVectorIterator[ 1 ].iov_base;
    length = pIoVectorIterator[ 1 ].iov_len;

    /* Encoded topic string. */
    TEST_ASSERT_EQUAL( topicFilterLength, length );
    TEST_ASSERT_EQUAL_UINT8_ARRAY( pTopicFilter, buffer, topicFilterLength );
    ( *pBytesToWrite ) += length;
}

/**
 * @brief Mocked transport writev to verify correct subscription
 * packet.
 *
 * @param[in] tcpSocket TCP socket.
 * @param[in] pMessage vectors to send
 * @param[in] bytesToWrite number of vectors
 *
 * @return Number of bytes sent; negative value on error;
 * 0 for timeout or 0 bytes sent.
 */
static int32_t transportWritevSubscribeSuccess( NetworkContext_t * pNetworkContext,
                                                TransportOutVector_t * pIoVectorIterator,
                                                size_t vectorsToBeSent )
{
    TEST_ASSERT_EQUAL( MQTT_SAMPLE_NETWORK_CONTEXT, pNetworkContext );
    int32_t bytesToWrite = 0;
    static int writeCount = 0;
    const uint8_t * buffer;
    size_t length;

    /* The header. */
    if( writeCount == 0 )
    {
        TEST_ASSERT_EQUAL( 5, vectorsToBeSent );

        buffer = pIoVectorIterator->iov_base;
        length = pIoVectorIterator->iov_len;

        TEST_ASSERT_EQUAL( length, SubscribeHeaderLength );
        TEST_ASSERT_EQUAL_UINT8_ARRAY( ( uint8_t * ) SubscribeHeader, buffer, SubscribeHeaderLength );

        bytesToWrite += length;
        pIoVectorIterator++;
        /* Property Length */
        buffer = pIoVectorIterator[ 0 ].iov_base;
        length = pIoVectorIterator[ 0 ].iov_len;

        TEST_ASSERT_EQUAL( 1, length );
        TEST_ASSERT_EQUAL_UINT8( 0x00, *buffer );

        bytesToWrite += length;
        pIoVectorIterator++;

        /* First topic filter. */
        verifyEncodedTopicString( pIoVectorIterator,
                                  MQTT_SAMPLE_TOPIC_FILTER,
                                  MQTT_SAMPLE_TOPIC_FILTER_LENGTH,
                                  MQTTQoS1,
                                  &bytesToWrite );

        writeCount++;

        pIoVectorIterator += 3;
    }
    else if( writeCount == 1 )
    {
        TEST_ASSERT_EQUAL( 6, vectorsToBeSent );

        /* Second topic filter. */
        verifyEncodedTopicString( pIoVectorIterator,
                                  MQTT_SAMPLE_TOPIC_FILTER1,
                                  MQTT_SAMPLE_TOPIC_FILTER_LENGTH1,
                                  MQTTQoS2,
                                  &bytesToWrite );

        pIoVectorIterator += 3;

        /* Third topic filter. */
        verifyEncodedTopicString( pIoVectorIterator,
                                  MQTT_SAMPLE_TOPIC_FILTER2,
                                  MQTT_SAMPLE_TOPIC_FILTER_LENGTH2,
                                  MQTTQoS0,
                                  &bytesToWrite );

        writeCount++;
    }
    else if( writeCount == 2 )
    {
        TEST_ASSERT_EQUAL( 3, vectorsToBeSent );

        /* Fourth topic filter. */
        verifyEncodedTopicString( pIoVectorIterator,
                                  MQTT_SAMPLE_TOPIC_FILTER3,
                                  MQTT_SAMPLE_TOPIC_FILTER_LENGTH3,
                                  MQTTQoS1,
                                  &bytesToWrite );

        writeCount++;
    }
    else
    {
        bytesToWrite = -1;
    }

    return bytesToWrite;
}

/**
 * @brief Mocked transport writev to verify correct subscription
 * packet.
 *
 * @param[in] tcpSocket TCP socket.
 * @param[in] pMessage vectors to send
 * @param[in] bytesToWrite number of vectors
 *
 * @return Number of bytes sent; negative value on error;
 * 0 for timeout or 0 bytes sent.
 */
static int32_t transportWritevUnsubscribeSuccess( NetworkContext_t * pNetworkContext,
                                                  TransportOutVector_t * pIoVectorIterator,
                                                  size_t vectorsToBeSent )
{
    TEST_ASSERT_EQUAL( MQTT_SAMPLE_NETWORK_CONTEXT, pNetworkContext );
    int32_t bytesToWrite = 0;
    static int writeCount = 0;
    const uint8_t * buffer;
    size_t length;

    /* The header. */
    if( writeCount == 0 )
    {
        TEST_ASSERT_EQUAL( 6, vectorsToBeSent );

        buffer = pIoVectorIterator->iov_base;
        length = pIoVectorIterator->iov_len;

        TEST_ASSERT_EQUAL( length, UnsubscribeHeaderLength );
        TEST_ASSERT_EQUAL_UINT8_ARRAY( ( uint8_t * ) UnsubscribeHeader, buffer, UnsubscribeHeaderLength );

        bytesToWrite += length;
        pIoVectorIterator++;

        buffer = pIoVectorIterator[ 0 ].iov_base;
        length = pIoVectorIterator[ 0 ].iov_len;

        TEST_ASSERT_EQUAL( 1, length );
        TEST_ASSERT_EQUAL_UINT8( 0x00, *buffer );

        bytesToWrite += length;
        pIoVectorIterator++;

        /* First topic filter. */
        verifyEncodedTopicStringUnsubscribe( pIoVectorIterator,
                                             MQTT_SAMPLE_TOPIC_FILTER,
                                             MQTT_SAMPLE_TOPIC_FILTER_LENGTH,
                                             &bytesToWrite );

        pIoVectorIterator += 2;

        /* Second topic filter. */
        verifyEncodedTopicStringUnsubscribe( pIoVectorIterator,
                                             MQTT_SAMPLE_TOPIC_FILTER1,
                                             MQTT_SAMPLE_TOPIC_FILTER_LENGTH1,
                                             &bytesToWrite );

        writeCount++;
    }
    else if( writeCount == 1 )
    {
        TEST_ASSERT_EQUAL( 4, vectorsToBeSent );

        /* Third topic filter. */
        verifyEncodedTopicStringUnsubscribe( pIoVectorIterator,
                                             MQTT_SAMPLE_TOPIC_FILTER2,
                                             MQTT_SAMPLE_TOPIC_FILTER_LENGTH2,
                                             &bytesToWrite );

        pIoVectorIterator += 2;

        /* Fourth topic filter. */
        verifyEncodedTopicStringUnsubscribe( pIoVectorIterator,
                                             MQTT_SAMPLE_TOPIC_FILTER3,
                                             MQTT_SAMPLE_TOPIC_FILTER_LENGTH3,
                                             &bytesToWrite );

        writeCount++;
    }
    else
    {
        bytesToWrite = -1;
    }

    return bytesToWrite;
}

/**
 * @brief Mocked failed transport writev.
 *
 * @param[in] tcpSocket TCP socket.
 * @param[in] pMessage vectors to send
 * @param[in] bytesToWrite number of vectors
 *
 * @return Number of bytes sent; negative value on error;
 * 0 for timeout or 0 bytes sent.
 */
static int32_t transportWritevFail( NetworkContext_t * pNetworkContext,
                                    TransportOutVector_t * pIoVectorIterator,
                                    size_t vectorsToBeSent )
{
    TEST_ASSERT_EQUAL( MQTT_SAMPLE_NETWORK_CONTEXT, pNetworkContext );
    int32_t bytesToWrite = 0;
    size_t i;

    for( i = 0; i < vectorsToBeSent; ++i )
    {
        bytesToWrite += pIoVectorIterator->iov_len;
        pIoVectorIterator++;
    }

    return bytesToWrite + 3;
}

static int32_t transportWritevError( NetworkContext_t * pNetworkContext,
                                     TransportOutVector_t * pIoVectorIterator,
                                     size_t vectorsToBeSent )
{
    ( void ) vectorsToBeSent;
    ( void ) pIoVectorIterator;

    TEST_ASSERT_EQUAL( MQTT_SAMPLE_NETWORK_CONTEXT, pNetworkContext );

    return -1;
}

/**
 * @brief Mocked successful transport send.
 *
 * @param[in] tcpSocket TCP socket.
 * @param[in] pMessage Data to send.
 * @param[in] bytesToWrite Length of data to send.
 *
 * @return Number of bytes sent; negative value on error;
 * 0 for timeout or 0 bytes sent.
 */
static int32_t transportSendSuccess( NetworkContext_t * pNetworkContext,
                                     const void * pBuffer,
                                     size_t bytesToWrite )
{
    TEST_ASSERT_EQUAL( MQTT_SAMPLE_NETWORK_CONTEXT, pNetworkContext );
    ( void ) pBuffer;
    return bytesToWrite;
}

/**
 * @brief Mocked failed transport send.
 */
static int32_t transportSendFailure( NetworkContext_t * pNetworkContext,
                                     const void * pBuffer,
                                     size_t bytesToWrite )
{
    ( void ) pNetworkContext;
    ( void ) pBuffer;
    ( void ) bytesToWrite;
    LogError( ( "transportSendFailure" ) );
    return -1;
}

/**
 * @brief Mocked transport send that always returns 0 bytes sent.
 */
static int32_t transportSendNoBytes( NetworkContext_t * pNetworkContext,
                                     const void * pBuffer,
                                     size_t bytesToWrite )
{
    ( void ) pNetworkContext;
    ( void ) pBuffer;
    ( void ) bytesToWrite;
    return 0;
}

/**
 * @brief Mocked transport send that succeeds then fails.
 */
static int32_t transportSendSucceedThenFail( NetworkContext_t * pNetworkContext,
                                             const void * pMessage,
                                             size_t bytesToSend )
{
    int32_t retVal = bytesToSend;
    static int counter = 0;

    ( void ) pNetworkContext;
    ( void ) pMessage;

    if( counter++ )
    {
        retVal = -1;
        counter = 0;
    }

    return retVal;
}

/**
 * @brief Mocked transport send that succeeds when sending connect then fails after that.
 */
static int32_t transportSendSucceedThenFailAfterConnect( NetworkContext_t * pNetworkContext,
                                                         const void * pMessage,
                                                         size_t bytesToSend )
{
    int32_t retVal = bytesToSend;
    static int counter = 0;

    ( void ) pNetworkContext;
    ( void ) pMessage;

    counter++;

    if( counter == 4 )
    {
        retVal = -1;
        counter = 0;
    }

    LogError( ( "transportSendSucceedThenFailAfterConnect: %d", retVal ) );
    return retVal;
}

/**
 * @brief Mocked transport send that only sends half of the bytes.
 */
static int32_t transportWritevPartialByte( NetworkContext_t * pNetworkContext,
                                           TransportOutVector_t * pIoVectorIterator,
                                           size_t vectorsToBeSent )
{
    int32_t bytesToWrite = 0;
    size_t i;

    ( void ) pNetworkContext;

    for( i = 0; i < vectorsToBeSent; ++i )
    {
        bytesToWrite += pIoVectorIterator->iov_len;
        pIoVectorIterator++;
    }

    if( bytesToWrite > 1 )
    {
        bytesToWrite /= 2;
    }

    return bytesToWrite;
}

/**
 * @brief Mocked successful transport read.
 *
 * @param[in] tcpSocket TCP socket.
 * @param[out] pBuffer Buffer for receiving data.
 * @param[in] bytesToRead Size of pBuffer.
 *
 * @return Number of bytes received; negative value on error.
 */
static int32_t transportRecvSuccess( NetworkContext_t * pNetworkContext,
                                     void * pBuffer,
                                     size_t bytesToRead )
{
    TEST_ASSERT_EQUAL( MQTT_SAMPLE_NETWORK_CONTEXT, pNetworkContext );
    ( void ) pBuffer;
    return bytesToRead;
}

static int32_t transportRecvOneSuccessOneFail( NetworkContext_t * pNetworkContext,
                                               void * pBuffer,
                                               size_t bytesToRead )
{
    TEST_ASSERT_EQUAL( MQTT_SAMPLE_NETWORK_CONTEXT, pNetworkContext );
    ( void ) pBuffer;

    if( receiveOnce == false )
    {
        receiveOnce = true;
        return bytesToRead;
    }
    else
    {
        return -1;
    }
}

/**
 * @brief Mocked failed transport read.
 */
static int32_t transportRecvFailure( NetworkContext_t * pNetworkContext,
                                     void * pBuffer,
                                     size_t bytesToRead )
{
    ( void ) pNetworkContext;
    ( void ) pBuffer;
    ( void ) bytesToRead;
    return -1;
}

/**
 * @brief Mocked transport reading one byte at a time.
 */
static int32_t transportRecvOneByte( NetworkContext_t * pNetworkContext,
                                     void * pBuffer,
                                     size_t bytesToRead )
{
    ( void ) pNetworkContext;
    ( void ) pBuffer;
    ( void ) bytesToRead;
    return 1;
}


/**
 * @brief Initialize the transport interface with the mocked functions for
 * send and receive.
 *
 * @brief param[in] pTransport The transport interface to use with the context.
 */
static void setupTransportInterface( TransportInterface_t * pTransport )
{
    pTransport->pNetworkContext = MQTT_SAMPLE_NETWORK_CONTEXT;
    pTransport->send = transportSendSuccess;
    pTransport->recv = transportRecvSuccess;
    pTransport->writev = transportWritevSuccess;
}

/**
 * @brief Initialize pNetworkBuffer using static buffer.
 *
 * @param[in] pNetworkBuffer Network buffer provided for the context.
 */
static void setupNetworkBuffer( MQTTFixedBuffer_t * const pNetworkBuffer )
{
    pNetworkBuffer->pBuffer = mqttBuffer;
    pNetworkBuffer->size = MQTT_TEST_BUFFER_LENGTH;
}

static int32_t transportRecvNoData( NetworkContext_t * pNetworkContext,
                                    void * pBuffer,
                                    size_t bytesToRead )
{
    ( void ) pNetworkContext;
    ( void ) pBuffer;
    ( void ) bytesToRead;
    return 0;
}

/**
 * @brief A mocked timer function that could be used on a device with no system
 * time.
 */
static uint32_t getTimeDummy( void )
{
    return 0;
}

/**
 * @brief Zero out a #ProcessLoopReturns_t.
 *
 * @param[in] pExpectParams Pointer to struct to reset.
 */
static void resetProcessLoopParams( ProcessLoopReturns_t * pExpectParams )
{
    pExpectParams->deserializeStatus = MQTTSuccess;
    pExpectParams->stateAfterDeserialize = MQTTStateNull;
    pExpectParams->updateStateStatus = MQTTSuccess;
    pExpectParams->serializeStatus = MQTTSuccess;
    pExpectParams->stateAfterSerialize = MQTTStateNull;
    pExpectParams->processLoopStatus = MQTTSuccess;
    pExpectParams->incomingPublish = false;
    pExpectParams->pPubInfo = NULL;
    pExpectParams->timeoutMs = MQTT_NO_TIMEOUT_MS;
    pExpectParams->willReasonCodeBeSet = false;
    pExpectParams->willSendPropsBeSet = false;
}

/**
 * @brief create default ackPropsBuilder
 *
 * @param[out] pAckPropsBuilder ackPropsBuilder to initialize
 */
static void setupackPropsBuilder( MQTTPropBuilder_t * pAckPropsBuilder )
{
    static uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    pAckPropsBuilder->pBuffer = ackPropsBuf;
    pAckPropsBuilder->currentIndex = 0;
    pAckPropsBuilder->bufferLength = ackPropsBufLength;
    pAckPropsBuilder->fieldSet = 0;
}

/**
 * @brief create default context
 *
 * @param[out] context to initialize
 */
static void setUPContext( MQTTContext_t * mqttContext )
{
    MQTTStatus_t mqttStatus;
    static TransportInterface_t transport = { 0 };
    static MQTTFixedBuffer_t networkBuffer = { 0 };
    static MQTTPubAckInfo_t incomingRecords[ 10 ] = { 0 };
    static MQTTPubAckInfo_t outgoingRecords[ 10 ] = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( mqttContext, 0x0, sizeof( MQTTContext_t ) );

    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    mqttStatus = MQTT_Init( mqttContext,
                            &transport,
                            getTime,
                            eventCallback,
                            &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    mqttContext->ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( mqttContext,
                                       outgoingRecords,
                                       10,
                                       incomingRecords,
                                       10, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

uint8_t currentPacketType;

/**
 * @brief This helper function is used to expect any calls from the process loop
 * to mocked functions belonging to an external header file. Its parameters
 * are used to provide return values for these mocked functions.
 */
static void expectProcessLoopCalls( MQTTContext_t * const pContext,
                                    ProcessLoopReturns_t * pExpectParams )
{
    MQTTStatus_t mqttStatus = MQTTSuccess;
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint32_t pingreqSize = MQTT_PACKET_PINGREQ_SIZE;
    bool expectMoreCalls = true;
    /* Copy values passed in the parameter struct. */
    MQTTStatus_t deserializeStatus = pExpectParams->deserializeStatus;
    MQTTPublishState_t stateAfterDeserialize = pExpectParams->stateAfterDeserialize;
    MQTTStatus_t updateStateStatus = pExpectParams->updateStateStatus;
    MQTTStatus_t serializeStatus = pExpectParams->serializeStatus;
    MQTTPublishState_t stateAfterSerialize = pExpectParams->stateAfterSerialize;
    MQTTStatus_t processLoopStatus = pExpectParams->processLoopStatus;
    bool incomingPublish = pExpectParams->incomingPublish;
    MQTTPublishInfo_t * pPubInfo = pExpectParams->pPubInfo;
    bool willReasonCodeBeSet = pExpectParams->willReasonCodeBeSet;
    bool willSendPropsBeSet = pExpectParams->willSendPropsBeSet;
    uint32_t packetTxTimeoutMs = 0U;

    /* Modify incoming packet depending on type to be tested. */
    incomingPacket.type = currentPacketType;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );

    /* More calls are expected only with the following packet types. */
    if( ( currentPacketType != MQTT_PACKET_TYPE_PUBLISH ) &&
        ( currentPacketType != MQTT_PACKET_TYPE_PUBACK ) &&
        ( currentPacketType != MQTT_PACKET_TYPE_PUBREC ) &&
        ( currentPacketType != MQTT_PACKET_TYPE_PUBREL ) &&
        ( currentPacketType != MQTT_PACKET_TYPE_PUBCOMP ) &&
        ( currentPacketType != MQTT_PACKET_TYPE_PINGRESP ) &&
        ( currentPacketType != MQTT_PACKET_TYPE_SUBACK ) &&
        ( currentPacketType != MQTT_PACKET_TYPE_UNSUBACK ) )
    {
        expectMoreCalls = false;
    }

    /* When no data is available, the process loop tries to send a PINGREQ. */
    if( modifyIncomingPacketStatus == MQTTNoDataAvailable )
    {
        packetTxTimeoutMs = 1000U * ( uint32_t ) pContext->keepAliveIntervalSec;

        if( PACKET_TX_TIMEOUT_MS < packetTxTimeoutMs )
        {
            packetTxTimeoutMs = PACKET_TX_TIMEOUT_MS;
        }

        if( pContext->waitingForPingResp == false )
        {
            if( ( ( packetTxTimeoutMs != 0U ) &&
                  ( ( globalEntryTime - pContext->lastPacketTxTime ) >= packetTxTimeoutMs ) ) ||
                ( ( PACKET_RX_TIMEOUT_MS != 0U ) &&
                  ( ( globalEntryTime - pContext->lastPacketRxTime ) >= PACKET_RX_TIMEOUT_MS ) ) )
            {
                MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
                /* Replace pointer parameter being passed to the method. */
                MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &pingreqSize );
                MQTT_SerializePingreq_ExpectAnyArgsAndReturn( serializeStatus );
            }
        }

        expectMoreCalls = false;
    }

    /* Deserialize based on the packet type (PUB or ACK) being received. */
    if( expectMoreCalls )
    {
        if( incomingPublish )
        {
            MQTT_DeserializePublish_ExpectAnyArgsAndReturn( deserializeStatus );

            if( pPubInfo != NULL )
            {
                MQTT_DeserializePublish_ReturnThruPtr_pPublishInfo( pPubInfo );
            }
        }
        else if( currentPacketType == MQTT_PACKET_TYPE_PINGRESP )
        {
            MQTT_DeserializeAck_ExpectAnyArgsAndReturn( deserializeStatus );
        }
        else if( ( currentPacketType == MQTT_PACKET_TYPE_SUBACK ) || ( currentPacketType == MQTT_PACKET_TYPE_UNSUBACK ) )
        {
            MQTT_DeserializeAck_ExpectAnyArgsAndReturn( deserializeStatus );
        }
        else
        {
            MQTT_DeserializeAck_ExpectAnyArgsAndReturn( deserializeStatus );
        }

        if( ( deserializeStatus != MQTTSuccess ) ||
            ( currentPacketType == MQTT_PACKET_TYPE_PINGRESP ) ||
            ( currentPacketType == MQTT_PACKET_TYPE_SUBACK ) ||
            ( currentPacketType == MQTT_PACKET_TYPE_UNSUBACK ) )
        {
            expectMoreCalls = false;
        }
    }

    /* Update state based on the packet type (PUB or ACK) being received. */
    if( expectMoreCalls )
    {
        if( incomingPublish )
        {
            MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( updateStateStatus );
            MQTT_UpdateStatePublish_ReturnThruPtr_pNewState( &stateAfterDeserialize );
        }
        else
        {
            MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( updateStateStatus );
            MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterDeserialize );
        }

        if( stateAfterDeserialize == MQTTPublishDone )
        {
            expectMoreCalls = false;
        }
        else
        {
            switch( updateStateStatus )
            {
                case MQTTSuccess:
                    expectMoreCalls = true;
                    break;

                case MQTTStateCollision:
                    /* Execution will continue regardless of the dup flag. */
                    expectMoreCalls = true;
                    MQTT_CalculateStatePublish_ExpectAnyArgsAndReturn( stateAfterDeserialize );
                    break;

                default:
                    expectMoreCalls = false;
            }
        }
    }

    /* Serialize the packet to be sent in response to the received packet. */
    if( expectMoreCalls )
    {
        if( ( updateStateStatus != MQTTStateCollision ) &&
            ( ( willSendPropsBeSet == true ) || ( willReasonCodeBeSet == true ) ) )
        {
            if( willSendPropsBeSet == true )
            {
                MQTT_ValidatePublishAckProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
            }

            serializeAckFixed_Stub( MQTTV5_SerializeAckFixed_cb );
            encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
            MQTT_GetAckPacketSize_ExpectAnyArgsAndReturn( serializeStatus );
        }
        else
        {
            MQTT_SerializeAck_ExpectAnyArgsAndReturn( serializeStatus );
        }

        if( serializeStatus != MQTTSuccess )
        {
            expectMoreCalls = false;
        }
    }

    if( expectMoreCalls && ( pContext->connectStatus != MQTTConnected ) )
    {
        expectMoreCalls = false;
    }

    /* Update the state based on the sent packet. */
    if( expectMoreCalls )
    {
        MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( ( stateAfterSerialize == MQTTStateNull ) ?
                                                    MQTTIllegalState : MQTTSuccess );
        MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterSerialize );
    }

    /* Expect the above calls when running MQTT_ProcessLoop. */

    mqttStatus = MQTT_ProcessLoop( pContext );
    TEST_ASSERT_EQUAL( processLoopStatus, mqttStatus );

    /* Any final assertions to end the test. */
    if( mqttStatus == MQTTSuccess )
    {
        if( currentPacketType == MQTT_PACKET_TYPE_PUBLISH )
        {
            TEST_ASSERT_TRUE( pContext->controlPacketSent );
        }

        if( currentPacketType == MQTT_PACKET_TYPE_PINGRESP )
        {
            TEST_ASSERT_FALSE( pContext->waitingForPingResp );
        }
    }
}

/* ========================================================================== */

/**
 * @brief Test that MQTT_Init is able to update the context object correctly.
 */
void test_MQTT_Init_Happy_Path( void )
{
    MQTTStatus_t mqttStatus = { 0 };
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    TEST_ASSERT_EQUAL( MQTTNotConnected, context.connectStatus );
    TEST_ASSERT_EQUAL( MQTT_FIRST_VALID_PACKET_ID, context.nextPacketId );
    TEST_ASSERT_EQUAL_PTR( getTime, context.getTime );
    TEST_ASSERT_EQUAL_PTR( eventCallback, context.appCallback );
    /* These Unity assertions take pointers and compare their contents. */
    TEST_ASSERT_EQUAL_MEMORY( &transport, &context.transportInterface, sizeof( transport ) );
    TEST_ASSERT_EQUAL_MEMORY( &networkBuffer, &context.networkBuffer, sizeof( networkBuffer ) );
}

/**
 * @brief Test that MQTT_Init clears pUserData and that the application can
 * read it back from the event callback through the context pointer.
 */
void test_MQTT_Init_UserData_AccessibleInEventCallback( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };
    MQTTPubAckInfo_t pIncomingCallback[ 10 ];
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTTPublishInfo_t publishInfo = { 0 };
    int userData = 0;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    /* Set pUserData before MQTT_Init to verify that MQTT_Init clears it. */
    context.pUserData = &userData;

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallbackUserData, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    TEST_ASSERT_NULL( context.pUserData );

    /* The application sets its data pointer after MQTT_Init. */
    context.pUserData = &userData;

    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context, NULL, 0, pIncomingCallback, 10, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;

    context.connectStatus = MQTTConnected;

    modifyIncomingPacketStatus = MQTTSuccess;

    /* Receive a QoS 1 PUBLISH so that the event callback is invoked. */
    currentPacketType = MQTT_PACKET_TYPE_PUBLISH;
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubAckSend;
    expectParams.stateAfterSerialize = MQTTPublishDone;
    expectParams.incomingPublish = true;
    publishInfo.qos = MQTTQoS1;
    expectParams.pPubInfo = &publishInfo;
    expectParams.willReasonCodeBeSet = true;
    expectParams.willSendPropsBeSet = true;
    pUserDataSeenInCallback = NULL;
    expectProcessLoopCalls( &context, &expectParams );

    TEST_ASSERT_EQUAL_PTR( &userData, pUserDataSeenInCallback );
}

/**
 * @brief Test that any NULL parameter causes MQTT_Init to return MQTTBadParameter.
 */
void test_MQTT_Init_Invalid_Params( void )
{
    MQTTStatus_t mqttStatus = { 0 };
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    /* Check that MQTTBadParameter is returned if any NULL parameters are passed. */
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( NULL, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( &context, NULL, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, NULL );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    /* Test if NULL is passed for any of the function pointers. */
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( &context, &transport, NULL, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( &context, &transport, getTime, NULL, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    transport.recv = NULL;
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    transport.recv = transportRecvSuccess;
    transport.send = NULL;
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}

/* ========================================================================== */

/**
 * @brief Test that NULL parameter causes MQTT_CheckConnectStatus to return MQTTBadParameter.
 */
void test_MQTT_CheckConnectStatus_invalid_params( void )
{
    MQTTStatus_t mqttStatus = { 0 };

    mqttStatus = MQTT_CheckConnectStatus( NULL );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}

/**
 * @brief Test that MQTT_CheckConnectStatus returns correct status corresponding to the connection status.
 */
void test_MQTT_CheckConnectStatus_return_correct_status( void )
{
    MQTTStatus_t mqttStatus = { 0 };
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    context.connectStatus = MQTTConnected;
    mqttStatus = MQTT_CheckConnectStatus( &context );
    TEST_ASSERT_EQUAL( MQTTStatusConnected, mqttStatus );

    context.connectStatus = MQTTNotConnected;
    mqttStatus = MQTT_CheckConnectStatus( &context );
    TEST_ASSERT_EQUAL( MQTTStatusNotConnected, mqttStatus );

    context.connectStatus = MQTTDisconnectPending;
    mqttStatus = MQTT_CheckConnectStatus( &context );
    TEST_ASSERT_EQUAL( MQTTStatusDisconnectPending, mqttStatus );
}

/* ========================================================================== */

/**
 * @brief Test that any NULL parameter causes MQTT_InitRetransmits to return MQTTBadParameter.
 */
void test_MQTT_InitRetransmits_Invalid_Params( void )
{
    MQTTStatus_t mqttStatus = { 0 };
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    /* Check that MQTTBadParameter is returned if any NULL parameters are passed. */
    mqttStatus = MQTT_InitRetransmits( NULL, publishStoreCallbackSuccess,
                                       publishRetrieveCallbackSuccess,
                                       publishClearCallback );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    mqttStatus = MQTT_InitRetransmits( &context, NULL,
                                       publishRetrieveCallbackSuccess,
                                       publishClearCallback );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    mqttStatus = MQTT_InitRetransmits( &context, publishStoreCallbackSuccess,
                                       NULL,
                                       publishClearCallback );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    mqttStatus = MQTT_InitRetransmits( &context, publishStoreCallbackSuccess,
                                       publishRetrieveCallbackSuccess,
                                       NULL );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}

/* ========================================================================== */

static uint8_t * serializeConnectFixedHeader_cb( uint8_t * pIndex,
                                                 const MQTTConnectInfo_t * pConnectInfo,
                                                 const MQTTPublishInfo_t * pWillInfo,
                                                 uint32_t remainingLength,
                                                 int numcallbacks )
{
    ( void ) pConnectInfo;
    ( void ) pWillInfo;
    ( void ) remainingLength;
    ( void ) numcallbacks;

    return pIndex;
}

/**
 * @brief Test MQTT_Connect, when the status is already MQTTConnected.
 */
void test_MQTT_Connect_sendConnect_already_connected( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t remainingLength;
    uint32_t packetSize;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* set MQTT Connection status as connected*/
    mqttContext.connectStatus = MQTTConnected;

    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    MQTTPropAdd_MaxPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreArg_pPacketSize();
    MQTT_GetConnectPacketSize_IgnoreArg_pRemainingLength();
    MQTT_GetConnectPacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetConnectPacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTStatusConnected, status );
}

/**
 * @brief Test MQTT_Connect, when the status is MQTTDisconnectPending.
 */
void test_MQTT_Connect_sendConnect_disconnect_pending( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t remainingLength;
    uint32_t packetSize;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Set MQTT Connection status as pending disconnect. */
    mqttContext.connectStatus = MQTTDisconnectPending;

    MQTTPropAdd_MaxPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreArg_pPacketSize();
    MQTT_GetConnectPacketSize_IgnoreArg_pRemainingLength();
    MQTT_GetConnectPacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetConnectPacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTStatusDisconnectPending, status );
}

/**
 * @brief Test MQTT_Connect, except for receiving the CONNACK.
 */
void test_MQTT_Connect_sendConnect_writev_error( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t remainingLength;
    uint32_t packetSize;

    setupTransportInterface( &transport );
    transport.writev = transportWritevError;
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Test network send failure from timeout in calling transport send. */
    mqttContext.transportInterface.send = transportSendNoBytes; /* Use mock send that always returns zero bytes. */
    MQTTPropAdd_MaxPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreArg_pPacketSize();
    MQTT_GetConnectPacketSize_IgnoreArg_pRemainingLength();
    MQTT_GetConnectPacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetConnectPacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );

    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );

    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}


/**
 * @brief Test MQTT_Connect, except for receiving the CONNACK.
 */
void test_MQTT_Connect_sendConnect1( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t remainingLength;
    uint32_t packetSize;

    setupTransportInterface( &transport );
    transport.writev = NULL;
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Test network send failure from timeout in calling transport send. */
    mqttContext.transportInterface.send = transportSendNoBytes; /* Use mock send that always returns zero bytes. */
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    MQTTPropAdd_MaxPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreArg_pPacketSize();
    MQTT_GetConnectPacketSize_IgnoreArg_pRemainingLength();
    MQTT_GetConnectPacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetConnectPacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );

    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}

/**
 * @brief Test MQTT_Connect, except for receiving the CONNACK.
 */
void test_MQTT_Connect_WillInfoWrong( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t remainingLength;
    uint32_t packetSize;
    MQTTPublishInfo_t willInfo;

    setupTransportInterface( &transport );
    transport.writev = transportWritevFail;
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &willInfo, 0, sizeof( MQTTPublishInfo_t ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Test network send failure from timeout in calling transport send. */
    mqttContext.transportInterface.send = transportSendNoBytes; /* Use mock send that always returns zero bytes. */
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    MQTTPropAdd_MaxPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreArg_pPacketSize();
    MQTT_GetConnectPacketSize_IgnoreArg_pRemainingLength();
    MQTT_GetConnectPacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetConnectPacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );

    status = MQTT_Connect( &mqttContext, &connectInfo, &willInfo, timeout, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief Test MQTT_Connect, except for receiving the CONNACK.
 */
void test_MQTT_Connect_sendConnect2( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t remainingLength;
    uint32_t packetSize;

    setupTransportInterface( &transport );
    transport.writev = NULL;
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Transport send failed when sending CONNECT. */

    /* Choose 10 bytes variable header + 1 byte payload for the remaining
     * length of the CONNECT. The packet size needs to be nonzero for this test
     * as that is the amount of bytes used in the call to send the packet. */
    packetSize = 13;
    remainingLength = 11;
    mqttContext.transportInterface.send = transportSendFailure;
    mqttContext.transportInterface.writev = NULL;
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    MQTTPropAdd_MaxPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreArg_pPacketSize();
    MQTT_GetConnectPacketSize_IgnoreArg_pRemainingLength();
    MQTT_GetConnectPacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetConnectPacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );

    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}

/**
 * @brief Test MQTT_Connect, except for receiving the CONNACK.
 */
void test_MQTT_Connect_ProperWIllInfo( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t remainingLength;
    uint32_t packetSize;
    MQTTPublishInfo_t willInfo;

    setupTransportInterface( &transport );
    transport.writev = NULL;
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &willInfo, 0, sizeof( MQTTPublishInfo_t ) );

    willInfo.pTopicName = "MQTTTopic";
    willInfo.topicNameLength = strlen( willInfo.pTopicName );
    willInfo.pPayload = "MQTTPayload";
    willInfo.payloadLength = strlen( willInfo.pPayload );

    connectInfo.pUserName = "MQTTUser";
    connectInfo.userNameLength = strlen( connectInfo.pUserName );
    connectInfo.pPassword = "NotSafePassword";
    connectInfo.passwordLength = strlen( connectInfo.pPassword );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Transport send failed when sending CONNECT. */

    /* Choose 10 bytes variable header + 1 byte payload for the remaining
     * length of the CONNECT. The packet size needs to be nonzero for this test
     * as that is the amount of bytes used in the call to send the packet. */
    packetSize = 13;
    remainingLength = 11;
    mqttContext.transportInterface.send = transportSendFailure;
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    MQTTPropAdd_MaxPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreArg_pPacketSize();
    MQTT_GetConnectPacketSize_IgnoreArg_pRemainingLength();
    MQTT_GetConnectPacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetConnectPacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );

    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    status = MQTT_Connect( &mqttContext, &connectInfo, &willInfo, timeout, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}

/**
 * @brief Test MQTT_Connect, with no payload in will message.
 */
void test_MQTT_Connect_ProperWIllInfoWithNoPayload( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t remainingLength;
    uint32_t packetSize;
    MQTTPublishInfo_t willInfo;

    setupTransportInterface( &transport );
    transport.writev = NULL;
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &willInfo, 0, sizeof( MQTTPublishInfo_t ) );

    willInfo.pTopicName = "MQTTTopic";
    willInfo.topicNameLength = strlen( willInfo.pTopicName );

    connectInfo.pUserName = "MQTTUser";
    connectInfo.userNameLength = strlen( connectInfo.pUserName );
    connectInfo.pPassword = "NotSafePassword";
    connectInfo.passwordLength = strlen( connectInfo.pPassword );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Transport send failed when sending CONNECT. */

    /* Choose 10 bytes variable header + 1 byte payload for the remaining
     * length of the CONNECT. The packet size needs to be nonzero for this test
     * as that is the amount of bytes used in the call to send the packet. */
    packetSize = 13;
    remainingLength = 11;
    mqttContext.transportInterface.send = transportSendFailure;
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    MQTTPropAdd_MaxPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreArg_pPacketSize();
    MQTT_GetConnectPacketSize_IgnoreArg_pRemainingLength();
    MQTT_GetConnectPacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetConnectPacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );

    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    status = MQTT_Connect( &mqttContext, &connectInfo, &willInfo, timeout, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}

/**
 * @brief Test MQTT_Connect, with payload in will message but the length is
 * zero.
 */
void test_MQTT_Connect_ProperWIllInfoWithPayloadButZeroLength( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t remainingLength;
    uint32_t packetSize;
    MQTTPublishInfo_t willInfo;

    setupTransportInterface( &transport );
    transport.writev = NULL;
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &willInfo, 0, sizeof( MQTTPublishInfo_t ) );

    willInfo.pTopicName = "MQTTTopic";
    willInfo.topicNameLength = strlen( willInfo.pTopicName );
    willInfo.pPayload = "Payload";
    willInfo.payloadLength = 0;

    connectInfo.pUserName = "MQTTUser";
    connectInfo.userNameLength = strlen( connectInfo.pUserName );
    connectInfo.pPassword = "NotSafePassword";
    connectInfo.passwordLength = strlen( connectInfo.pPassword );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Transport send failed when sending CONNECT. */

    /* Choose 10 bytes variable header + 1 byte payload for the remaining
     * length of the CONNECT. The packet size needs to be nonzero for this test
     * as that is the amount of bytes used in the call to send the packet. */
    packetSize = 13;
    remainingLength = 11;
    mqttContext.transportInterface.send = transportSendFailure;
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    MQTTPropAdd_MaxPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreArg_pPacketSize();
    MQTT_GetConnectPacketSize_IgnoreArg_pRemainingLength();
    MQTT_GetConnectPacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetConnectPacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );

    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    status = MQTT_Connect( &mqttContext, &connectInfo, &willInfo, timeout, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}

void test_MQTT_Connect3()
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    bool sessionPresent = false;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    MQTTPropAdd_MaxPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    /*  No connect Properties */
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTBadParameter );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, 0U, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief Test MQTT_Connect, except for receiving the CONNACK.
 */
void test_MQTT_Connect_sendConnect4( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Check parameters */
    status = MQTT_Connect( NULL, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    status = MQTT_Connect( &mqttContext, NULL, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, NULL, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief Test MQTT_Connect, except for receiving the CONNACK.
 */
void test_MQTT_Connect_sendConnect5( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t remainingLength;
    uint32_t packetSize;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Send the CONNECT successfully. This provides branch coverage for sendPacket. */
    mqttContext.transportInterface.send = transportSendSuccess;
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    MQTTPropAdd_MaxPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetConnectPacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );

    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    /* We know the send was successful if MQTT_GetIncomingPacketTypeAndLength()
     * is called. */
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTRecvFailed );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTRecvFailed, status );
}

/**
 * @brief Test MQTT_Connect, except for receiving the CONNACK.
 */
void test_MQTT_Connect_sendConnect6( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    connectInfo.pClientIdentifier = MQTT_CLIENT_IDENTIFIER;
    connectInfo.clientIdentifierLength = sizeof( MQTT_CLIENT_IDENTIFIER ) - 1;

    MQTTPropAdd_MaxPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( 2 );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTNoMemory, status );
}

void test_MQTT_Connect_error_path()
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    MQTTPublishInfo_t willInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    uint32_t receiveMax = 128;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &willInfo, 0x0, sizeof( MQTTPublishInfo_t ) );
    memset( &connectInfo, 0x0, sizeof( MQTTConnectInfo_t ) );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* With non-NULL Will. */
    mqttContext.connectStatus = MQTTNotConnected;
    mqttContext.keepAliveIntervalSec = 0;

    MQTTPropBuilder_t propBuilder = { 0 };
    uint8_t buf[ 500 ];
    size_t bufLength = sizeof( buf );
    propBuilder.pBuffer = buf;
    propBuilder.bufferLength = bufLength;

    propBuilder.currentIndex = 200;

    MQTTPropBuilder_t willPropsBuilder = { 0 };
    uint8_t wbuf[ 500 ];
    size_t wbufLength = sizeof( wbuf );
    willPropsBuilder.pBuffer = wbuf;
    willPropsBuilder.bufferLength = wbufLength;

    willPropsBuilder.currentIndex = 10;

    willInfo.pTopicName = "test";
    willInfo.topicNameLength = 4;
    willInfo.pPayload = "Payload";
    willInfo.payloadLength = 7;

    connectInfo.pUserName = "abcd";
    connectInfo.userNameLength = 3;
    connectInfo.passwordLength = 4;
    connectInfo.pPassword = "1234";
    mqttContext.transportInterface.send = transportSendSuccess;
    MQTT_ValidateWillProperties_ExpectAnyArgsAndReturn( MQTTSuccess );

    MQTT_ValidateConnectProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ValidateConnectProperties_ReturnThruPtr_pPacketMaxSizeValue( &receiveMax );
    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    updateContextWithConnectProps_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTRecvFailed );
    status = MQTT_Connect( &mqttContext, &connectInfo, &willInfo, timeout, &sessionPresent, &propBuilder, &willPropsBuilder );
    TEST_ASSERT_EQUAL_INT( MQTTRecvFailed, status );

    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTRecvFailed );

    status = MQTT_Connect( &mqttContext, &connectInfo, &willInfo, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTRecvFailed, status );

    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTRecvFailed );
    status = MQTT_Connect( &mqttContext, &connectInfo, &willInfo, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTRecvFailed, status );

    status = MQTT_Connect( NULL, &connectInfo, &willInfo, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    willInfo.pTopicName = NULL;
    mqttContext.transportInterface.send = transportSendSuccess;
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    status = MQTT_Connect( &mqttContext, &connectInfo, &willInfo, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

void test_MQTT_Connect_UncleanSessionIncorrectState( void )
{
    bool sessionPresent = true;
    MQTTStatus_t status;
    MQTTPublishState_t pubRelState = MQTTPubRelSend;
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &globalMQTTContext, 0x0, sizeof( globalMQTTContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    MQTT_Init( &globalMQTTContext, &transport, getTime, eventCallback, &networkBuffer );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;

    /* Test 1. No packets to resend reestablishing a session. */
    /* successful receive CONNACK packet. */
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;

    /* Test case when broker sends session present flag. */
    globalMQTTContext.transportInterface.recv = transportRecvSuccess;
    connectInfo.cleanSession = false;
    globalMQTTContext.transportInterface.send = transportSendSuccess;

    /* One packet found in ack pending state with valid packet ID but invalid state, Sent
     * PUBREL successfully. */
    globalMQTTContext.connectStatus = MQTTNotConnected;
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( 1 );
    MQTT_PubrelToResend_ReturnThruPtr_pState( &pubRelState );

    /* Serialize Ack successful. */
    MQTT_SerializeAck_Stub( MQTT_SerializeAck_SuccessAndSetDisconnect );

    status = MQTT_Connect( &globalMQTTContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTStatusNotConnected, status );
    TEST_ASSERT_EQUAL_INT( MQTTNotConnected, globalMQTTContext.connectStatus );
}

void test_MQTT_Connect_UncleanSessionIncorrectState1( void )
{
    bool sessionPresent = true;
    MQTTStatus_t status;
    MQTTPublishState_t pubRelState = MQTTPubRelSend;
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &globalMQTTContext, 0x0, sizeof( globalMQTTContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    MQTT_Init( &globalMQTTContext, &transport, getTime, eventCallback, &networkBuffer );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;

    /* Test 1. No packets to resend reestablishing a session. */
    /* successful receive CONNACK packet. */
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;

    /* Test case when broker sends session present flag. */
    globalMQTTContext.transportInterface.recv = transportRecvSuccess;
    connectInfo.cleanSession = false;
    globalMQTTContext.transportInterface.send = transportSendSuccess;

    /* One packet found in ack pending state with valid packet ID but invalid state, Sent
     * PUBREL successfully. */
    globalMQTTContext.connectStatus = MQTTNotConnected;
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    /* Check when the disconnect is pending. */
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( 1 );
    MQTT_PubrelToResend_ReturnThruPtr_pState( &pubRelState );

    /* Serialize Ack successful. */
    MQTT_SerializeAck_Stub( MQTT_SerializeAck_SuccessAndSetDisconnPending );

    status = MQTT_Connect( &globalMQTTContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTStatusDisconnectPending, status );
    TEST_ASSERT_EQUAL_INT( MQTTDisconnectPending, globalMQTTContext.connectStatus );
}

void test_MQTT_Connect_receiveConnack( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 0;
    bool sessionPresent, sessionPresentExpected;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTConnectionProperties_t properties = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.recv = transportRecvFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &properties, 0x0, sizeof( properties ) );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    /* Everything before receiving the CONNACK should succeed. */
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );

    /* Nothing received from transport interface. Set timeout to 2 for branch coverage. */
    timeout = 2;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTNoDataAvailable );
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTNoDataAvailable );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTNoDataAvailable, status );


    /* Did not receive a CONNACK. */
    incomingPacket.type = MQTT_PACKET_TYPE_PINGRESP;
    incomingPacket.remainingLength = 0;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadResponse, status );

    /* Transport receive failure when receiving rest of packet. */
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;
    timeout = 2;
    mqttContext.transportInterface.recv = transportRecvFailure;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTRecvFailed, status );

    mqttContext.transportInterface.recv = transportRecvSuccess;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTBadResponse );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadResponse, status );

    /* Test case when broker sends session present flag in response to a
     * clean session connection request. */
    mqttContext.transportInterface.recv = transportRecvSuccess;
    connectInfo.cleanSession = true;
    sessionPresentExpected = true;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresentExpected );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadResponse, status );
}

/**
 * @brief Test CONNACK reception in MQTT_Connect.
 */
void test_MQTT_Connect_receiveConnack_retries( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };

    /* Same set of tests with retries. MQTT_MAX_CONNACK_RECEIVE_RETRY_COUNT is 2*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.recv = transportRecvFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    /* Everything before receiving the CONNACK should succeed. */
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );

    /* Test with retries. MQTT_MAX_CONNACK_RECEIVE_RETRY_COUNT is 2.
     * Nothing received from transport interface. */
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTNoDataAvailable );
    /* 2 retries. */
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTNoDataAvailable );
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTNoDataAvailable );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, 0U, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTNoDataAvailable, status );

    /* Did not receive a CONNACK. */
    incomingPacket.type = MQTT_PACKET_TYPE_PINGRESP;
    incomingPacket.remainingLength = 0;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, 0U, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadResponse, status );

    /* Transport receive failure when receiving rest of packet. */
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, 0U, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTRecvFailed, status );

    /* Bad response when deserializing CONNACK. */
    mqttContext.transportInterface.recv = transportRecvSuccess;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTBadResponse );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, 0U, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadResponse, status );
}

void test_MQTT_Connect_partial_receive( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 0;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.recv = transportRecvNoData;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    /* Everything before receiving the CONNACK should succeed. */
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;

    /* Timeout in receiving entire packet, for branch coverage. This is due to the fact that the mocked
     * receive function always returns 0 bytes read. */
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTRecvFailed, status );

    /* Update to use mock receive function that receives one byte at a time for the
     * rest of the test. */
    mqttContext.transportInterface.recv = transportRecvOneByte;
    timeout = 10;

    /* Not enough space for packet, discard it. */
    mqttContext.networkBuffer.size = 2;
    incomingPacket.remainingLength = 3;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTRecvFailed, status );

    /* Discard packet, no timeout provided. This should fail since multiple
     * iterations of the discard loop are required to discard the packet, but only
     * one will run. */
    mqttContext.transportInterface.recv = transportRecvSuccess;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, 0, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTRecvFailed, status );

    /* Timeout while discarding packet. */
    /* (Mocked) read only one byte at a time to ensure timeout will occur. */
    mqttContext.transportInterface.recv = transportRecvOneByte;
    incomingPacket.remainingLength = 20;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTRecvFailed, status );

    /* Receive failure while discarding packet. */
    mqttContext.transportInterface.recv = transportRecvFailure;
    /* Test with dummy get time function to make sure there are no infinite loops. */
    mqttContext.getTime = getTimeDummy;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, MQTT_NO_TIMEOUT_MS, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTRecvFailed, status );
}

/**
 * @brief Test resend of pending acks in MQTT_Connect.
 */
void test_MQTT_Connect_resendPendingAcks( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent, sessionPresentResult;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;

    /* Test 1. No packets to resend reestablishing a session. */
    /* successful receive CONNACK packet. */
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    /* Return with a session present flag. */
    sessionPresent = true;
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    /* No packets to resend. */
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_TYPE_INVALID );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresentResult, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );
    TEST_ASSERT_TRUE( sessionPresentResult );
}

/**
 * @brief Test resend of pending acks in MQTT_Connect.
 */
void test_MQTT_Connect_resendPendingAcks1( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent, sessionPresentResult;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint16_t packetIdentifier = 1;
    MQTTPublishState_t pubRelState = MQTTPubRelSend;

    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;
    /* Return with a session present flag. */
    sessionPresent = true;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;

    /* Test 2. One packet found in ack pending state, but Sending ack failed. */
    sessionPresentResult = false;
    mqttContext.connectStatus = MQTTNotConnected;
    mqttContext.keepAliveIntervalSec = 0;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( packetIdentifier );
    MQTT_PubrelToResend_ReturnThruPtr_pState( &pubRelState );
    /* Serialize Ack failure. */
    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTBadParameter );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresentResult, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
    TEST_ASSERT_EQUAL_INT( MQTTDisconnectPending, mqttContext.connectStatus );
    TEST_ASSERT_TRUE( sessionPresentResult );
}

/**
 * @brief Test resend of pending acks in MQTT_Connect.
 */
void test_MQTT_Connect_resendPendingAcks2( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent = true, sessionPresentResult;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint16_t packetIdentifier = 1;
    MQTTPublishState_t pubRelState = MQTTPubRelSend;

    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;

    /* Test 3. One packet found in ack pending state, but Transport Send failed. */
    sessionPresentResult = false;
    mqttContext.connectStatus = MQTTNotConnected;
    mqttContext.keepAliveIntervalSec = 0;
    mqttContext.transportInterface.send = transportSendFailure;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( packetIdentifier );
    MQTT_PubrelToResend_ReturnThruPtr_pState( &pubRelState );
    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresentResult, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
    TEST_ASSERT_EQUAL_INT( MQTTDisconnectPending, mqttContext.connectStatus );
    TEST_ASSERT_TRUE( sessionPresentResult );
    mqttContext.transportInterface.send = transportSendSuccess;
}

/**
 * @brief Test resend of pending acks in MQTT_Connect.
 */
void test_MQTT_Connect_resendPendingAcks3( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent = true;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint16_t packetIdentifier = 1;
    MQTTPublishState_t pubRelState = MQTTPubRelSend;

    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;

    /* Test 4. One packet found in ack pending state, Sent
     * PUBREL successfully. */
    mqttContext.connectStatus = MQTTNotConnected;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( packetIdentifier );
    MQTT_PubrelToResend_ReturnThruPtr_pState( &pubRelState );
    /* Serialize Ack successful. */
    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    /* Query for any remaining packets pending to ack. */
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_ID_INVALID );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );
}

/**
 * @brief Test resend of pending acks in MQTT_Connect.
 */
void test_MQTT_Connect_resendPendingAcks4( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent = true;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint16_t packetIdentifier = 1;
    MQTTPublishState_t pubRelState = MQTTPubRelSend;

    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;

    /* Test 5. Three packets found in ack pending state. Sent PUBREL successfully
     * for first and failed for second and no attempt for third. */
    mqttContext.keepAliveIntervalSec = 0;
    mqttContext.connectStatus = MQTTNotConnected;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    /* First packet. */
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( packetIdentifier );
    MQTT_PubrelToResend_ReturnThruPtr_pState( &pubRelState );
    /* Serialize Ack successful. */
    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    /* Second packet. */
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( packetIdentifier + 1 );
    MQTT_PubrelToResend_ReturnThruPtr_pState( &pubRelState );
    /* Serialize Ack failed. */
    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTBadParameter );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
    TEST_ASSERT_EQUAL_INT( MQTTDisconnectPending, mqttContext.connectStatus );
}

/**
 * @brief Test resend of pending acks in MQTT_Connect.
 */
void test_MQTT_Connect_resendPendingAcks5( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent = true;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint16_t packetIdentifier = 1;
    MQTTPublishState_t pubRelState = MQTTPubRelSend;

    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;

    /* Test 6. Two packets found in ack pending state. Sent PUBREL successfully
     * for first and failed for second. */
    mqttContext.connectStatus = MQTTNotConnected;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    /* First packet. */
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( packetIdentifier );
    MQTT_PubrelToResend_ReturnThruPtr_pState( &pubRelState );
    /* Serialize Ack successful. */
    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    /* Second packet. */
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( packetIdentifier + 1 );
    MQTT_PubrelToResend_ReturnThruPtr_pState( &pubRelState );
    /* Serialize Ack successful. */
    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    /* Query for any remaining packets pending to ack. */
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_ID_INVALID );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );
}

/**
 * @brief Test resend of pending acks in MQTT_Connect.
 */
void test_MQTT_Connect_resendPendingAcks6( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent = true;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint16_t packetIdentifier = 1;
    MQTTPublishState_t pubRelState = MQTTPubRelSend;

    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;

    /* Test 7. One packet found in ack pending state. Sent PUBREL successfully
     * for first but failed to update the state. */
    mqttContext.connectStatus = MQTTNotConnected;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    /* First packet. */
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( packetIdentifier );
    MQTT_PubrelToResend_ReturnThruPtr_pState( &pubRelState );
    /* Serialize Ack successful. */
    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    /* Failed to update the state. */
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTBadResponse );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadResponse, status );
}

/**
 * @brief Test resend of pending acks in MQTT_Connect.
 */
void test_MQTT_Connect_resendPendingAcks7( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint16_t packetIdentifier = 1;
    MQTTPublishState_t pubRelState = MQTTPubRelSend;
    bool sessionPresent;

    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;

    /* Test 8: One publish found in ack pending state with valid packet ID but invalid state. */
    mqttContext.connectStatus = MQTTNotConnected;
    pubRelState = MQTTStateNull;

    /* A session must be present for the pending-ack resend path to run. */
    sessionPresent = true;
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( packetIdentifier );
    MQTT_PubrelToResend_ReturnThruPtr_pState( &pubRelState );

    /* Query for any remaining packets pending to ack - nothing to send. */
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_ID_INVALID );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );
}

/**
 * @brief Test resend of pending acks in MQTT_Connect.
 */
void test_MQTT_Connect_resendPendingAcks8( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    bool sessionPresent;

    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;

    /* Test 9: Success, non zero record count. */
    MQTTPubAckInfo_t outgoingRecords, incomingRecords;
    mqttContext.connectStatus = MQTTNotConnected;
    mqttContext.outgoingPublishRecordMaxCount = 1;
    mqttContext.incomingPublishRecordMaxCount = 1;
    mqttContext.outgoingPublishRecordMaxCountConfigured = 1;
    mqttContext.incomingPublishRecordMaxCountConfigured = 1;
    mqttContext.outgoingPublishRecords = &outgoingRecords;
    mqttContext.incomingPublishRecords = &incomingRecords;
    mqttContext.connectionProperties.receiveMax = 1;
    mqttContext.connectionProperties.serverReceiveMax = 1;
    sessionPresent = false;

    memset( &outgoingRecords, 0xAB, sizeof( outgoingRecords ) );
    memset( &incomingRecords, 0xAB, sizeof( incomingRecords ) );

    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );

    TEST_ASSERT_EACH_EQUAL_UINT8( 0, ( uint8_t * ) &incomingRecords, sizeof( incomingRecords ) );
    TEST_ASSERT_EACH_EQUAL_UINT8( 0, ( uint8_t * ) &outgoingRecords, sizeof( outgoingRecords ) );
}

/**
 * @brief Test resend of publshes in MQTT_Connect.
 */
void test_MQTT_Connect_resendUnAckedPublishes( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent, sessionPresentResult;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t * localPublishCopyBuffer = ( uint8_t * ) "Hello world!";
    uint8_t ackPropsBuf[ 100 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    publishCopyBuffer = localPublishCopyBuffer;
    publishCopyBufferSize = sizeof( "Hello world!" );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &mqttContext,
                          &outgoingRecords, 4,
                          &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    mqttContext.connectionProperties.receiveMax = UINT16_MAX;
    mqttContext.connectionProperties.serverReceiveMax = UINT16_MAX;

    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = ackPropsBuf;
    mqttContext.ackPropsBuffer.bufferLength = ackPropsBufLength;

    MQTT_InitRetransmits( &mqttContext, publishStoreCallbackSuccess,
                          publishRetrieveCallbackSuccess,
                          publishClearCallback );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;

    /* Test 1. Connecting with a clean session. Clear all callback successfully executes */
    /* successful receive CONNACK packet. */
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    /* Return with a session absent flag. */
    sessionPresent = false;
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );

    MQTT_PublishToResend_ExpectAnyArgsAndReturn( 1 );
    MQTT_PublishToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_TYPE_INVALID );

    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( 1 );
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_TYPE_INVALID );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresentResult, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );
    TEST_ASSERT_FALSE( sessionPresentResult );
}

void test_MQTT_Connect_resendUnAckedPublishes2( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent, sessionPresentResult;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t * localPublishCopyBuffer = ( uint8_t * ) "Hello world!";
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    publishCopyBuffer = localPublishCopyBuffer;
    publishCopyBufferSize = sizeof( "Hello world!" );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &mqttContext,
                          &outgoingRecords, 4,
                          &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = ackPropsBuf;
    mqttContext.ackPropsBuffer.bufferLength = ackPropsBufLength;

    MQTT_InitRetransmits( &mqttContext, publishStoreCallbackSuccess,
                          publishRetrieveCallbackSuccess,
                          publishClearCallback );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;
    mqttContext.clearFunction = publishClearCallback;

    /* Test 3. No publishes to resend reestablishing a session. */
    /* successful receive CONNACK packet. */
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    /* Return with a session present flag. */
    sessionPresent = true;
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    /* No acks to resend. */
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_TYPE_INVALID );
    /* No publishes to resend. */
    MQTT_PublishToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_TYPE_INVALID );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresentResult, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );
    TEST_ASSERT_TRUE( sessionPresentResult );
}

void test_MQTT_Connect_resendUnAckedPublishes3( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent, sessionPresentResult;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint16_t packetIdentifier = 1;
    /* MQTTPublishState_t pubRelState = MQTTPubRelSend; */
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    /* MQTTPublishState_t expectedState = { 0 }; */
    uint8_t * localPublishCopyBuffer = ( uint8_t * ) "Hello world!";
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    publishCopyBuffer = localPublishCopyBuffer;
    publishCopyBufferSize = sizeof( "Hello world!" );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &mqttContext,
                          &outgoingRecords, 4,
                          &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = ackPropsBuf;
    mqttContext.ackPropsBuffer.bufferLength = ackPropsBufLength;

    MQTT_InitRetransmits( &mqttContext, publishStoreCallbackSuccess,
                          publishRetrieveCallbackSuccess,
                          publishClearCallback );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;
    /* Test 4. One publish packet found to resend, but retrieve failed. */
    sessionPresentResult = false;
    mqttContext.connectStatus = MQTTNotConnected;
    mqttContext.keepAliveIntervalSec = 0;
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;
    sessionPresent = true;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_TYPE_INVALID );
    MQTT_PublishToResend_ExpectAnyArgsAndReturn( packetIdentifier );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    mqttContext.retrieveFunction = publishRetrieveCallbackFailed;
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresentResult, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTPublishRetrieveFailed, status );
    TEST_ASSERT_EQUAL_INT( MQTTDisconnectPending, mqttContext.connectStatus );
    TEST_ASSERT_TRUE( sessionPresentResult );
}

void test_MQTT_Connect_resendUnAckedPublishes4( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent, sessionPresentResult;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint16_t packetIdentifier = 1;
    /* MQTTPublishState_t pubRelState = MQTTPubRelSend; */
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    /* MQTTPublishState_t expectedState = { 0 }; */
    uint8_t * localPublishCopyBuffer = ( uint8_t * ) "Hello world!";
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    publishCopyBuffer = localPublishCopyBuffer;
    publishCopyBufferSize = sizeof( "Hello world!" );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &mqttContext,
                          &outgoingRecords, 4,
                          &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = ackPropsBuf;
    mqttContext.ackPropsBuffer.bufferLength = ackPropsBufLength;

    MQTT_InitRetransmits( &mqttContext, publishStoreCallbackSuccess,
                          publishRetrieveCallbackSuccess,
                          publishClearCallback );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;
    mqttContext.retrieveFunction = publishRetrieveCallbackSuccess;

    /* Test 5. One publish packet found to resend, but Transport Send failed. */
    sessionPresentResult = false;
    mqttContext.connectStatus = MQTTNotConnected;
    mqttContext.keepAliveIntervalSec = 0;
    mqttContext.transportInterface.writev = NULL;
    mqttContext.transportInterface.send = transportSendSucceedThenFailAfterConnect;
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;
    sessionPresent = true;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_TYPE_INVALID );
    MQTT_PublishToResend_ExpectAnyArgsAndReturn( packetIdentifier );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresentResult, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
    TEST_ASSERT_EQUAL_INT( MQTTDisconnectPending, mqttContext.connectStatus );
    TEST_ASSERT_TRUE( sessionPresentResult );
}

void test_MQTT_Connect_resendUnAckedPublishes5( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint16_t packetIdentifier = 1;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t * localPublishCopyBuffer = ( uint8_t * ) "Hello world!";
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    publishCopyBuffer = localPublishCopyBuffer;
    publishCopyBufferSize = sizeof( "Hello world!" );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &mqttContext,
                          &outgoingRecords, 4,
                          &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = ackPropsBuf;
    mqttContext.ackPropsBuffer.bufferLength = ackPropsBufLength;

    MQTT_InitRetransmits( &mqttContext, publishStoreCallbackSuccess,
                          publishRetrieveCallbackSuccess,
                          publishClearCallback );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;
    mqttContext.transportInterface.send = transportSendSuccess;

    /* Test 6. One publish packet found to resend, Sent successfully. */
    mqttContext.connectStatus = MQTTNotConnected;
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;
    sessionPresent = true;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_TYPE_INVALID );
    MQTT_PublishToResend_ExpectAnyArgsAndReturn( packetIdentifier );
    MQTT_PublishToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_TYPE_INVALID );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    /* Query for any remaining packets pending to ack. */
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );
}


void test_MQTT_Connect_resendUnAckedPublishes6( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint16_t packetIdentifier = 1;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t * localPublishCopyBuffer = ( uint8_t * ) "Hello world!";

    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    publishCopyBuffer = localPublishCopyBuffer;
    publishCopyBufferSize = sizeof( "Hello world!" );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &mqttContext,
                          &outgoingRecords, 4,
                          &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = ackPropsBuf;
    mqttContext.ackPropsBuffer.bufferLength = ackPropsBufLength;

    MQTT_InitRetransmits( &mqttContext, publishStoreCallbackSuccess,
                          publishRetrieveCallbackSuccessThenFail,
                          publishClearCallback );

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;

    /* Test 7. Two publish packets found to resend. Sent successfully
     * for first and failed for second. */
    mqttContext.keepAliveIntervalSec = 0;
    mqttContext.connectStatus = MQTTNotConnected;
    sessionPresent = true;
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_TYPE_INVALID );
    /* First packet. */
    MQTT_PublishToResend_ExpectAnyArgsAndReturn( packetIdentifier );
    /* Second packet. */
    MQTT_PublishToResend_ExpectAnyArgsAndReturn( packetIdentifier + 1 );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTPublishRetrieveFailed, status );
    TEST_ASSERT_EQUAL_INT( MQTTDisconnectPending, mqttContext.connectStatus );
}

#define MQTT_STATE_ARRAY_MAX_COUNT    1

void test_MQTT_Connect_happy_path1()
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    bool sessionPresent;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint32_t receiveMax = 128;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );


    /* CONNACK receive with timeoutMs=0. Retry logic will be used. */
    mqttContext.connectStatus = MQTTNotConnected;
    mqttContext.keepAliveIntervalSec = 0;
    sessionPresent = false;
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;
    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_IgnoreAndReturn( MQTTSuccess );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, 0U, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );
    TEST_ASSERT_FALSE( mqttContext.waitingForPingResp );

    /*Test MQTT_Connect with NULL buffer of propBuilder.*/
    mqttContext.connectStatus = MQTTNotConnected;
    MQTTPropBuilder_t propBuilder;
    propBuilder.pBuffer = NULL;
    MQTTPublishInfo_t willInfo = { 0 };
    willInfo.pTopicName = "willTopic";
    willInfo.topicNameLength = 10;
    MQTT_ValidateWillProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ValidateConnectProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ValidateConnectProperties_ReturnThruPtr_pPacketMaxSizeValue( &receiveMax );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_IgnoreAndReturn( MQTTSuccess );
    status = MQTT_Connect( &mqttContext, &connectInfo, &willInfo, 0U, &sessionPresent, &propBuilder, &propBuilder );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );

    mqttContext.connectStatus = MQTTNotConnected;
    uint8_t buf[ 10 ];
    incomingPacket.pRemainingData = buf;
    incomingPacket.remainingLength = 2;
    buf[ 1 ] = MQTT_REASON_CONNACK_IMPLEMENTATION_SPECIFIC_ERROR;
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTServerRefused );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, 0U, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTServerRefused, status );
}

/**
 * @brief Test success case for MQTT_Connect().
 */
void test_MQTT_Connect_happy_path2()
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent = false;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;
    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    /* Success. */
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_IgnoreAndReturn( MQTTSuccess );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );
}

/**
 * @brief Test success case for MQTT_Connect().
 */
void test_MQTT_Connect_happy_path3()
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    MQTTPublishInfo_t willInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent = false;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &willInfo, 0x0, sizeof( MQTTPublishInfo_t ) );
    memset( &connectInfo, 0x0, sizeof( MQTTConnectInfo_t ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* With non-NULL Will. */
    mqttContext.connectStatus = MQTTNotConnected;
    mqttContext.keepAliveIntervalSec = 0;

    willInfo.pTopicName = "test";
    willInfo.topicNameLength = 4;
    willInfo.pPayload = "Payload";
    willInfo.payloadLength = 7;
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );

    status = MQTT_Connect( &mqttContext, &connectInfo, &willInfo, timeout, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );
}

/**
 * @brief Test success case for MQTT_Connect().
 */
void test_MQTT_Connect_happy_path4()
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent;
    bool sessionPresentExpected;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords[ 10 ] = { 0 };
    MQTTPubAckInfo_t outgoingRecords[ 10 ] = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &mqttContext,
                          outgoingRecords, 10,
                          incomingRecords, 10, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = ackPropsBuf;
    mqttContext.ackPropsBuffer.bufferLength = ackPropsBufLength;

    /* Request to establish a clean session. */
    mqttContext.connectStatus = MQTTNotConnected;
    mqttContext.keepAliveIntervalSec = 0;
    connectInfo.cleanSession = true;
    sessionPresentExpected = false;

    /* Populate some state records to make sure they are cleared since a clean session
     * will be established. */
    mqttContext.outgoingPublishRecords[ 0 ].packetId = 1;
    mqttContext.outgoingPublishRecords[ 0 ].qos = MQTTQoS2;
    mqttContext.outgoingPublishRecords[ 0 ].publishState = MQTTPublishSend;
    mqttContext.incomingPublishRecords[ MQTT_STATE_ARRAY_MAX_COUNT - 1 ].packetId = 1;

    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;

    /* Set ping response flag to true to ensure it will be cleared. */
    mqttContext.waitingForPingResp = true;
    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresentExpected );
    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );
    TEST_ASSERT_FALSE( mqttContext.waitingForPingResp );
    TEST_ASSERT_FALSE( sessionPresent );
    /* Test old records were cleared. */
    TEST_ASSERT_EQUAL_MEMORY( &outgoingRecords,
                              mqttContext.outgoingPublishRecords,
                              sizeof( outgoingRecords ) );
    TEST_ASSERT_EQUAL_MEMORY( &incomingRecords,
                              mqttContext.incomingPublishRecords,
                              sizeof( incomingRecords ) );
}

/**
 * @brief Test success case for MQTT_Connect().
 */
void test_MQTT_Connect_happy_path5()
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent, sessionPresentExpected;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };


    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Request to establish a session if present and session present is received
     * from broker. */
    mqttContext.connectStatus = MQTTNotConnected;
    mqttContext.keepAliveIntervalSec = 0;
    mqttContext.waitingForPingResp = true;
    connectInfo.cleanSession = false;
    sessionPresentExpected = true;

    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresentExpected );
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_TYPE_INVALID );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );
    TEST_ASSERT_TRUE( sessionPresent );
    TEST_ASSERT_FALSE( mqttContext.waitingForPingResp );
}

/**
 * @brief Test success case for MQTT_Connect().
 */
void test_MQTT_Connect_happy_path6()
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    bool sessionPresent = false;
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* CONNACK receive with timeoutMs=0. Retry logic will  be used.
     * #MQTTNoDataAvailable for first #MQTT_GetIncomingPacketTypeAndLength
     * and success in the second time. */
    mqttContext.connectStatus = MQTTNotConnected;
    mqttContext.keepAliveIntervalSec = 0;
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;

    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTNoDataAvailable );
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_IgnoreAndReturn( MQTTSuccess );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, 0U, &sessionPresent, NULL, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_INT( MQTTConnected, mqttContext.connectStatus );
    TEST_ASSERT_EQUAL_INT( connectInfo.keepAliveSeconds, mqttContext.keepAliveIntervalSec );
    TEST_ASSERT_FALSE( mqttContext.waitingForPingResp );
}

/* ========================================================================== */

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    MQTTConnectionProperties_t properties = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };

    const uint16_t PACKET_ID = 1;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    memset( &properties, 0x0, sizeof( properties ) );

    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_InitStatefulQoS( &mqttContext,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = ackPropsBuf;
    mqttContext.ackPropsBuffer.bufferLength = ackPropsBufLength;

    mqttContext.connectStatus = MQTTConnected;

    MQTTPropBuilder_t propBuilder = { 0 };
    uint8_t buf[ 500 ];
    size_t bufLength = sizeof( buf );
    propBuilder.pBuffer = buf;
    propBuilder.bufferLength = bufLength;
    propBuilder.currentIndex = 2;

    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    status = MQTT_Publish( &mqttContext, &publishInfo, PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );

    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTBadParameter );
    status = MQTT_Publish( &mqttContext, &publishInfo, PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );


    publishInfo.qos = 0;
    publishInfo.pTopicName = "ab";
    publishInfo.topicNameLength = 2;
    publishInfo.retain = 1;
    publishInfo.dup = 1;
    publishInfo.pPayload = "Payload";
    publishInfo.payloadLength = 7;

    MQTT_ValidatePublishProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    status = MQTT_Publish( &mqttContext, &publishInfo, PACKET_ID, &propBuilder );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );

    propBuilder.pBuffer = NULL;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    status = MQTT_Publish( &mqttContext, &publishInfo, PACKET_ID, &propBuilder );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    propBuilder.pBuffer = buf;

    MQTT_ValidatePublishProperties_ExpectAnyArgsAndReturn( MQTTBadParameter );
    status = MQTT_Publish( &mqttContext, &publishInfo, PACKET_ID, &propBuilder );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish2( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;

    const uint16_t PACKET_ID = 1;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    status = MQTT_Publish( &mqttContext, NULL, PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish3( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    publishInfo.qos = MQTTQoS1;
    status = MQTT_Publish( &mqttContext, &publishInfo, 0, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish4( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;

    const uint16_t PACKET_ID = 1;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    publishInfo.payloadLength = 1;
    publishInfo.pPayload = NULL;
    status = MQTT_Publish( &mqttContext, &publishInfo, PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish5( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    /* transport.send = transportSendFailure; */

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Bad Parameter when getting packet size. */
    publishInfo.qos = MQTTQoS0;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTBadParameter );
    status = MQTT_Publish( &mqttContext, &publishInfo, 0, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish6( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Always return success from now on. */
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTNoMemory );
    status = MQTT_Publish( &mqttContext, &publishInfo, 0, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTNoMemory, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish_Storing_Publish_Success( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    MQTTPublishState_t expectedState = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &mqttContext,
                          &outgoingRecords, 4,
                          &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = ackPropsBuf;
    mqttContext.ackPropsBuffer.bufferLength = ackPropsBufLength;

    MQTT_InitRetransmits( &mqttContext, publishStoreCallbackSuccess,
                          publishRetrieveCallbackSuccess,
                          publishClearCallback );

    mqttContext.connectStatus = MQTTConnected;

    publishInfo.qos = MQTTQoS1;

    expectedState = MQTTPublishSend;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_ReserveState_ExpectAnyArgsAndReturn( MQTTSuccess );

    MQTT_UpdateDuplicatePublishFlag_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateDuplicatePublishFlag_ExpectAnyArgsAndReturn( MQTTSuccess );

    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStatePublish_ReturnThruPtr_pNewState( &expectedState );

    mqttContext.transportInterface.send = transportSendSuccess;
    status = MQTT_Publish( &mqttContext, &publishInfo, 1, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish_Storing_Publish_Success_For_Duplicate_Publish( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    MQTTPublishState_t expectedState = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &mqttContext,
                          &outgoingRecords, 4,
                          &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = ackPropsBuf;
    mqttContext.ackPropsBuffer.bufferLength = ackPropsBufLength;

    MQTT_InitRetransmits( &mqttContext, publishStoreCallbackSuccess,
                          publishRetrieveCallbackSuccess,
                          publishClearCallback );

    mqttContext.connectStatus = MQTTConnected;

    publishInfo.qos = MQTTQoS1;
    publishInfo.dup = true;

    expectedState = MQTTPublishSend;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_ReserveState_ExpectAnyArgsAndReturn( MQTTSuccess );

    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStatePublish_ReturnThruPtr_pNewState( &expectedState );

    mqttContext.transportInterface.send = transportSendSuccess;
    status = MQTT_Publish( &mqttContext, &publishInfo, 1, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish_Storing_Publish_Failed( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &mqttContext,
                          &outgoingRecords, 4,
                          &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = ackPropsBuf;
    mqttContext.ackPropsBuffer.bufferLength = ackPropsBufLength;

    MQTT_InitRetransmits( &mqttContext, publishStoreCallbackFailed,
                          publishRetrieveCallbackSuccess,
                          publishClearCallback );

    mqttContext.connectStatus = MQTTConnected;

    publishInfo.qos = MQTTQoS1;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_ReserveState_ExpectAnyArgsAndReturn( MQTTSuccess );

    MQTT_UpdateDuplicatePublishFlag_ExpectAnyArgsAndReturn( MQTTSuccess );

    /* The publish send fails after a fresh state reservation, so the reserved
    * record must be rolled back to avoid leaking the outgoing record slot. */
    MQTT_RemoveStateRecord_ExpectAndReturn( &mqttContext, 1, MQTTSuccess );

    mqttContext.transportInterface.send = transportSendSuccess;
    status = MQTT_Publish( &mqttContext, &publishInfo, 1, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTPublishStoreFailed, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish_Storing_Publish_Failed_Due_To_Dup_Flag_Not_Set( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &mqttContext,
                          &outgoingRecords, 4,
                          &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = ackPropsBuf;
    mqttContext.ackPropsBuffer.bufferLength = ackPropsBufLength;

    MQTT_InitRetransmits( &mqttContext, publishStoreCallbackFailed,
                          publishRetrieveCallbackSuccess,
                          publishClearCallback );

    mqttContext.connectStatus = MQTTConnected;

    publishInfo.qos = MQTTQoS1;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_ReserveState_ExpectAnyArgsAndReturn( MQTTSuccess );

    MQTT_UpdateDuplicatePublishFlag_ExpectAnyArgsAndReturn( MQTTBadParameter );

    /* The publish send fails after a fresh state reservation, so the reserved
    * record must be rolled back to avoid leaking the outgoing record slot. */
    MQTT_RemoveStateRecord_ExpectAndReturn( &mqttContext, 1, MQTTSuccess );

    mqttContext.transportInterface.send = transportSendSuccess;
    status = MQTT_Publish( &mqttContext, &publishInfo, 1, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}


/**
 * @brief Test that MQTT_Publish rolls back a newly reserved outgoing publish
 * record when the PUBLISH send itself fails, so the record slot is not leaked.
 */
void test_MQTT_Publish_SendFailed_RollsBackReservedState( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;
    MQTTPubAckInfo_t outgoingPublishRecord[ 10 ];
    uint16_t packetId = 10;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    /* Force the PUBLISH onto the byte-send path and make that send fail. */
    transport.writev = NULL;
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    /* A new (non-duplicate) QoS1 publish reserves a fresh outgoing record. */
    MQTT_ReserveState_ExpectAnyArgsAndReturn( MQTTSuccess );
    /* Because the send fails, that record must be released (not leaked). */
    MQTT_RemoveStateRecord_ExpectAndReturn( &mqttContext, packetId, MQTTSuccess );

    mqttContext.outgoingPublishRecordMaxCount = 10;
    mqttContext.outgoingPublishRecords = outgoingPublishRecord;
    mqttContext.connectStatus = MQTTConnected;

    publishInfo.qos = MQTTQoS1;
    publishInfo.dup = false;
    publishInfo.pPayload = "TestPublish";
    publishInfo.payloadLength = strlen( publishInfo.pPayload );
    publishInfo.pTopicName = "TestTopic";
    publishInfo.topicNameLength = strlen( publishInfo.pTopicName );

    status = MQTT_Publish( &mqttContext, &publishInfo, packetId, NULL );

    /* Send failure is reported to the caller; MQTT_UpdateStatePublish is not
     * called (gated on success) and the reserved record was rolled back. */
    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}


/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish_DuplicatePublish( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;
    MQTTPubAckInfo_t outgoingPublishRecord[ 10 ];

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Always return success from now on. */
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTT_ReserveState_ExpectAnyArgsAndReturn( MQTTStateCollision );
    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );

    mqttContext.outgoingPublishRecordMaxCount = 10;
    mqttContext.outgoingPublishRecords = outgoingPublishRecord;
    mqttContext.connectStatus = MQTTConnected;

    publishInfo.qos = MQTTQoS1;
    publishInfo.dup = true;
    publishInfo.pPayload = "TestPublish";
    publishInfo.payloadLength = strlen( publishInfo.pPayload );
    publishInfo.pTopicName = "TestTopic";
    publishInfo.topicNameLength = strlen( publishInfo.pTopicName );

    status = MQTT_Publish( &mqttContext, &publishInfo, 10, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

void test_MQTT_Publish_DuplicatePublish2( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;
    MQTTPubAckInfo_t outgoingPublishRecord[ 10 ];

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Always return success from now on. */
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ReserveState_ExpectAnyArgsAndReturn( MQTTStateCollision );

    mqttContext.outgoingPublishRecordMaxCount = 10;
    mqttContext.outgoingPublishRecords = outgoingPublishRecord;
    mqttContext.connectStatus = MQTTConnected;

    publishInfo.qos = MQTTQoS1;
    publishInfo.dup = false;
    publishInfo.pPayload = "TestPublish";
    publishInfo.payloadLength = strlen( publishInfo.pPayload );
    publishInfo.pTopicName = "TestTopic";
    publishInfo.topicNameLength = strlen( publishInfo.pTopicName );

    status = MQTT_Publish( &mqttContext, &publishInfo, 10, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTStateCollision, status );
}

/**
 * @brief Test that MQTT_Publish works as intended when the connection status is anything but MQTTConnected.
 */
void test_MQTT_Publish_not_connected( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Test 1 connection status is MQTTNotConnected */
    mqttContext.connectStatus = MQTTNotConnected;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Publish( &mqttContext, &publishInfo, 10, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTStatusNotConnected, status );

    /* Test 2 connection status is MQTTDisconnectPending */
    mqttContext.connectStatus = MQTTDisconnectPending;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Publish( &mqttContext, &publishInfo, 10, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTStatusDisconnectPending, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish_DuplicatePublish_UpdateFailed( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;
    MQTTPubAckInfo_t outgoingPublishRecord[ 10 ];

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    mqttContext.connectStatus = MQTTConnected;

    /* Always return success from now on. */
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_ReserveState_ExpectAnyArgsAndReturn( MQTTStateCollision );
    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSendFailed );

    mqttContext.outgoingPublishRecordMaxCount = 10;
    mqttContext.outgoingPublishRecords = outgoingPublishRecord;

    publishInfo.qos = MQTTQoS1;
    publishInfo.dup = true;
    publishInfo.pPayload = "TestPublish";
    publishInfo.payloadLength = strlen( publishInfo.pPayload );
    publishInfo.pTopicName = "TestTopic";
    publishInfo.topicNameLength = strlen( publishInfo.pTopicName );

    status = MQTT_Publish( &mqttContext, &publishInfo, 10, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish_WriteVSendsPartialBytes( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;
    MQTTPubAckInfo_t outgoingPublishRecord[ 10 ];
    size_t headerLen = 5;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.writev = transportWritevPartialByte;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Always return success from now on. */
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ReturnThruPtr_headerSize( &headerLen );
    MQTT_ReserveState_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );

    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    mqttContext.outgoingPublishRecordMaxCount = 10;
    mqttContext.outgoingPublishRecords = outgoingPublishRecord;
    mqttContext.connectStatus = MQTTConnected;

    publishInfo.qos = MQTTQoS1;
    publishInfo.dup = false;
    publishInfo.pPayload = "TestPublish";
    publishInfo.payloadLength = strlen( publishInfo.pPayload );
    publishInfo.pTopicName = "TestTopic";
    publishInfo.topicNameLength = strlen( publishInfo.pTopicName );

    status = MQTT_Publish( &mqttContext, &publishInfo, 10, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

void test_MQTT_Publish7( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.writev = NULL;
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    mqttContext.connectStatus = MQTTConnected;

    /* We need sendPacket to be called with at least 1 byte to send, so that
     * it can return failure. This argument is the output of serializing the
     * publish header. */
    publishInfo.pPayload = "Test";
    publishInfo.payloadLength = 4;
    status = MQTT_Publish( &mqttContext, &publishInfo, 0, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish8( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.writev = NULL;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* We want to test the first call to sendPacket within sendPublish succeeding,
     * and the second one failing. */
    mqttContext.transportInterface.send = transportSendSucceedThenFail;

    mqttContext.connectStatus = MQTTConnected;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    publishInfo.pPayload = "Test";
    publishInfo.payloadLength = 4;
    status = MQTT_Publish( &mqttContext, &publishInfo, 0, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish9( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    mqttContext.connectStatus = MQTTConnected;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    mqttContext.transportInterface.send = transportSendSuccess;
    status = MQTT_Publish( &mqttContext, &publishInfo, 0, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish10( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    mqttContext.connectStatus = MQTTConnected;

    /* Test that sending a publish without a payload succeeds. */
    publishInfo.pPayload = NULL;
    publishInfo.payloadLength = 0;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    status = MQTT_Publish( &mqttContext, &publishInfo, 0, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish11( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;
    const uint16_t PACKET_ID = 1;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    mqttContext.connectStatus = MQTTConnected;

    /* Restore the test payload and length. */
    publishInfo.pPayload = "Test";
    publishInfo.payloadLength = 4;
    /* Now for non zero QoS, which uses state engine. */
    publishInfo.qos = MQTTQoS2;

    status = MQTT_Publish( &mqttContext, &publishInfo, PACKET_ID, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish12( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;
    MQTTPublishState_t expectedState = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };

    const uint16_t PACKET_ID = 1;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback2, &networkBuffer );

    publishInfo.qos = MQTTQoS1;

    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &mqttContext,
                          &outgoingRecords, 4,
                          &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = ackPropsBuf;
    mqttContext.ackPropsBuffer.bufferLength = ackPropsBufLength;

    mqttContext.outgoingPublishRecords[ 0 ].packetId = 1;
    mqttContext.outgoingPublishRecords[ 0 ].qos = MQTTQoS2;
    mqttContext.outgoingPublishRecords[ 0 ].publishState = MQTTPublishSend;
    mqttContext.outgoingPublishRecords->packetId = 1;

    mqttContext.outgoingPublishRecords->qos = MQTTQoS2;

    mqttContext.connectStatus = MQTTConnected;

    expectedState = MQTTPublishSend;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_ReserveState_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStatePublish_ReturnThruPtr_pNewState( &expectedState );

    status = MQTT_Publish( &mqttContext, &publishInfo, PACKET_ID, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish14( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;

    const uint16_t PACKET_ID = 1;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    mqttContext.connectStatus = MQTTConnected;

    /* Duplicate publish. dup flag is marked by application. */
    publishInfo.dup = true;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    status = MQTT_Publish( &mqttContext, &publishInfo, PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

/**
 * @brief Test that MQTT_Publish works as intended.
 */
void test_MQTT_Publish15( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;
    const uint16_t PACKET_ID = 1;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.writev = transportWritevSuccess;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &publishInfo, 0x0, sizeof( publishInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    mqttContext.connectStatus = MQTTConnected;

    /* Duplicate publish. dup flag is marked by application.
     * State record is not present. */
    publishInfo.dup = true;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    status = MQTT_Publish( &mqttContext, &publishInfo, PACKET_ID, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

/**
 * @brief Test that verifies that the MQTT_Publish API detects a timeout
 * and returns failure when the transport send function is unable to send any data
 * over the network.
 */
void test_MQTT_Publish_Send_Timeout( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t status;

    setupNetworkBuffer( &networkBuffer );
    setupTransportInterface( &transport );
    transport.writev = NULL;

    /* Set the transport send function to the mock that always returns zero
     * bytes for the test. */
    transport.send = transportSendNoBytes;

    /* Initialize the MQTT context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    mqttContext.connectStatus = MQTTConnected;

    /* Setup for making sure that the test results in calling sendPacket function
     * where calls to transport send function are made (repeatedly to send packet
     * over the network).*/
    memset( &publishInfo, 0, sizeof( MQTTPublishInfo_t ) );
    publishInfo.pPayload = "Test";
    publishInfo.payloadLength = 4;
    MQTT_ValidatePublishParams_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPublishPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_SerializePublishHeaderWithoutTopic_ExpectAnyArgsAndReturn( MQTTSuccess );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    /* Call the API function under test and expect that it detects a timeout in sending
     * MQTT packet over the network. */
    status = MQTT_Publish( &mqttContext, &publishInfo, 0, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}

/* ========================================================================== */

/**
 * @brief Test that MQTT_Disconnect works as intended when the connection is already disconnected.
 */
void test_MQTT_Disconnect_already_disconnected( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t disconnectSize = 2;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    mqttContext.connectStatus = MQTTNotConnected;

    /* Send failure with network error. */
    MQTT_GetDisconnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetDisconnectPacketSize_ReturnThruPtr_pPacketSize( &disconnectSize );
    MQTTSuccessFailReasonCode_t reasonCode = MQTT_REASON_DISCONNECT_NORMAL_DISCONNECTION;
    status = MQTT_Disconnect( &mqttContext, NULL, &reasonCode );
    TEST_ASSERT_EQUAL( MQTTStatusNotConnected, status );
}

void test_MQTTV5_Disconnect()
{
    MQTTStatus_t status;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSuccessFailReasonCode_t reasonCode = 0x00;
    MQTTPropBuilder_t propBuilder = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );

    context.connectStatus = MQTTConnected;
    /* Invalid parameters. */
    status = MQTT_Disconnect( NULL, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    /* Reason code must be provided when properties are provided. */
    status = MQTT_Disconnect( &context, &propBuilder, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    MQTT_GetDisconnectPacketSize_ExpectAnyArgsAndReturn( MQTTBadParameter );
    status = MQTT_Disconnect( &context, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    uint8_t buf[ 10 ];
    propBuilder.pBuffer = buf;

    MQTT_ValidateDisconnectProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetDisconnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeDisconnectFixed_Stub( MQTTV5_SerializeDisconnectFixed_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    status = MQTT_Disconnect( &context, &propBuilder, &reasonCode );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );

    /*Test MQTT_Disconnect with NULL property buffer.*/
    context.connectStatus = MQTTConnected;
    propBuilder.pBuffer = NULL;
    MQTT_GetDisconnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeDisconnectFixed_Stub( MQTTV5_SerializeDisconnectFixed_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    reasonCode = MQTT_REASON_DISCONNECT_NORMAL_DISCONNECTION;
    status = MQTT_Disconnect( &context, &propBuilder, &reasonCode );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    propBuilder.pBuffer = buf;

    /*Send failed*/
    context.connectStatus = MQTTConnected;
    context.transportInterface.send = transportSendFailure;
    context.transportInterface.writev = NULL;
    MQTT_GetDisconnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeDisconnectFixed_Stub( MQTTV5_SerializeDisconnectFixed_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    reasonCode = MQTT_REASON_DISCONNECT_NORMAL_DISCONNECTION;
    status = MQTT_Disconnect( &context, NULL, &reasonCode );
    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}

/**
 * @brief Test that MQTT_Disconnect works as intended.
 */
void test_MQTT_Disconnect2( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTStatus_t status;
    uint8_t buffer[ 10 ];
    uint8_t * bufPtr = buffer;
    NetworkContext_t networkContext = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t disconnectSize = 2;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    networkContext.buffer = &bufPtr;
    transport.pNetworkContext = &networkContext;
    transport.writev = NULL;
    transport.recv = transportRecvSuccess;
    transport.send = transportSendFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    mqttContext.connectStatus = MQTTConnected;

    /* Send failure with network error. */
    MQTT_GetDisconnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetDisconnectPacketSize_ReturnThruPtr_pPacketSize( &disconnectSize );
    serializeDisconnectFixed_Stub( MQTTV5_SerializeDisconnectFixed_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    status = MQTT_Disconnect( &mqttContext, NULL, 0x00 );
    TEST_ASSERT_EQUAL( MQTTSendFailed, status );
    TEST_ASSERT_EQUAL( MQTTNotConnected, mqttContext.connectStatus );
}

/**
 * @brief Test that MQTT_Disconnect works as intended.
 */
void test_MQTT_Disconnect3( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTStatus_t status;
    uint8_t buffer[ 10 ];
    uint8_t * bufPtr = buffer;
    NetworkContext_t networkContext = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    networkContext.buffer = &bufPtr;
    transport.pNetworkContext = &networkContext;
    transport.recv = transportRecvSuccess;
    transport.send = transportSendFailure;
    transport.writev = NULL;
    transport.send = transportSendNoBytes;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    mqttContext.connectStatus = MQTTConnected;

    /* Send failure with timeout in calling transport send. */
    MQTT_GetDisconnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeDisconnectFixed_Stub( MQTTV5_SerializeDisconnectFixed_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    status = MQTT_Disconnect( &mqttContext, NULL, 0x00 );
    TEST_ASSERT_EQUAL( MQTTSendFailed, status );
}

/**
 * @brief Test that MQTT_Disconnect works as intended.
 */
void test_MQTT_Disconnect4( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTStatus_t status;
    uint8_t buffer[ 10 ];
    uint8_t * bufPtr = buffer;
    NetworkContext_t networkContext = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t disconnectSize = 2;

    /* Fill the buffer with garbage data. */
    memset( mqttBuffer, 0xAB, MQTT_TEST_BUFFER_LENGTH );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    networkContext.buffer = &bufPtr;
    transport.pNetworkContext = &networkContext;
    transport.recv = transportRecvSuccess;
    transport.send = transportSendFailure;
    transport.writev = NULL;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    mqttContext.connectStatus = MQTTConnected;

    /* Successful send. */
    mqttContext.transportInterface.send = mockSend;
    MQTT_ValidateDisconnectProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetDisconnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetDisconnectPacketSize_ReturnThruPtr_pPacketSize( &disconnectSize );
    serializeDisconnectFixed_Stub( MQTTV5_SerializeDisconnectFixed_cb ); /* Write a disconnect packet into the buffer. */
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    mqttBuffer[ 0 ] = MQTT_PACKET_TYPE_DISCONNECT;

    MQTTPropBuilder_t propBuffer = { 0 };
    uint8_t buf[ 10 ];
    propBuffer.pBuffer = buf;
    propBuffer.bufferLength = sizeof( buf );
    propBuffer.currentIndex = 5;
    MQTTSuccessFailReasonCode_t reasonCode = 0x00;

    status = MQTT_Disconnect( &mqttContext, &propBuffer, &reasonCode );

    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    TEST_ASSERT_EQUAL( MQTTNotConnected, mqttContext.connectStatus );
    /* At disconnect, the buffer is cleared of any pending packets. */
    TEST_ASSERT_EACH_EQUAL_UINT8( 0, mqttBuffer, MQTT_TEST_BUFFER_LENGTH );
}

/**
 * @brief Test that MQTT_Disconnect works as intended when status is disconnect pending.
 */
void test_MQTT_Disconnect4_status_disconnect_pending( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTStatus_t status;
    uint8_t buffer[ 10 ];
    uint8_t * bufPtr = buffer;
    NetworkContext_t networkContext = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t disconnectSize = 2;

    /* Fill the buffer with garbage data. */
    memset( mqttBuffer, 0xAB, MQTT_TEST_BUFFER_LENGTH );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    networkContext.buffer = &bufPtr;
    transport.pNetworkContext = &networkContext;
    transport.recv = transportRecvSuccess;
    transport.send = transportSendFailure;
    transport.writev = NULL;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    mqttContext.connectStatus = MQTTDisconnectPending;

    /* Successful send. */
    mqttContext.transportInterface.send = mockSend;
    MQTT_GetDisconnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetDisconnectPacketSize_ReturnThruPtr_pPacketSize( &disconnectSize );
    serializeDisconnectFixed_Stub( MQTTV5_SerializeDisconnectFixed_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    /* Write a disconnect packet into the buffer. */
    mqttBuffer[ 0 ] = MQTT_PACKET_TYPE_DISCONNECT;

    status = MQTT_Disconnect( &mqttContext, NULL, 0 );

    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    TEST_ASSERT_EQUAL( MQTTNotConnected, mqttContext.connectStatus );
    /* At disconnect, the buffer is cleared of any pending packets. */
    TEST_ASSERT_EACH_EQUAL_UINT8( 0, mqttBuffer, MQTT_TEST_BUFFER_LENGTH );
}

/**
 * @brief Test that MQTT_GetPacketId works as intended.
 */
void test_MQTT_GetPacketId( void )
{
    MQTTContext_t mqttContext = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint16_t packetId;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    /* Verify parameters. */
    packetId = MQTT_GetPacketId( NULL );
    TEST_ASSERT_EQUAL_INT( 0, packetId );

    packetId = MQTT_GetPacketId( &mqttContext );
    TEST_ASSERT_EQUAL_INT( 1, packetId );
    TEST_ASSERT_EQUAL_INT( 2, mqttContext.nextPacketId );

    mqttContext.nextPacketId = UINT16_MAX;
    packetId = MQTT_GetPacketId( &mqttContext );
    TEST_ASSERT_EQUAL_INT( UINT16_MAX, packetId );
    TEST_ASSERT_EQUAL_INT( 1, mqttContext.nextPacketId );
}

/* ========================================================================== */

/**
 * @brief Test that NULL pContext causes MQTT_ProcessLoop to return MQTTBadParameter.
 */
void test_MQTT_ProcessLoop_Invalid_Params( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t mqttStatus = MQTT_ProcessLoop( NULL );

    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    setupTransportInterface( &transport );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    /* Get time function cannot be NULL. */
    context.getTime = NULL;
    mqttStatus = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
    /* Restore the time function for the next test. */
    context.getTime = getTime;

    /* The fixed network buffer cannot be NULL. */
    context.networkBuffer.pBuffer = NULL;

    mqttStatus = MQTT_ProcessLoop( &context );

    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}

void test_MQTT_ProcessLoop_discardPacket( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTStatus_t mqttStatus;

    setupNetworkBuffer( &networkBuffer );
    setupTransportInterface( &transport );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.networkBuffer.size = 20;

    incomingPacket.type = currentPacketType;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );

    mqttStatus = MQTT_ProcessLoop( &context );

    TEST_ASSERT_EQUAL( MQTTRecvFailed, mqttStatus );
}

void test_MQTT_ProcessLoop_IncomingBufferNotInit( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t mqttStatus;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );

    /* First byte shows that it is a publish type packet. */
    mqttBuffer[ 0 ] = MQTT_PACKET_TYPE_PUBLISH;
    /* Length of the packet. */
    mqttBuffer[ 1 ] = 20;

    incomingPacket.type = MQTT_PACKET_TYPE_PUBLISH;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );

    /* Assume QoS = 1. */
    publishInfo.qos = MQTTQoS1;

    MQTT_DeserializePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializePublish_ReturnThruPtr_pPublishInfo( &publishInfo );

    mqttStatus = MQTT_ProcessLoop( &context );

    TEST_ASSERT_EQUAL( MQTTRecvFailed, mqttStatus );
}

void test_MQTT_ProcessLoop_IncomingBufferNotInitQoS0( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t mqttStatus;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    isEventCallbackInvoked = false;

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );

    /* First byte shows that it is a publish type packet. */
    mqttBuffer[ 0 ] = MQTT_PACKET_TYPE_PUBLISH;
    /* Length of the packet. */
    mqttBuffer[ 1 ] = 20;

    incomingPacket.type = MQTT_PACKET_TYPE_PUBLISH;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );

    /* Assume QoS = 1. */
    publishInfo.qos = MQTTQoS0;

    MQTT_DeserializePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializePublish_ReturnThruPtr_pPublishInfo( &publishInfo );

    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );

    mqttStatus = MQTT_ProcessLoop( &context );

    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    TEST_ASSERT_EQUAL( true, isEventCallbackInvoked );
}

void test_MQTT_ProcessLoop_HandleKeepAlive( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t mqttStatus;

    setupTransportInterface( &transport );
    transport.recv = transportRecvNoData;
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );

    /* Set this value such that the library will be forced to send keep alive. */
    context.waitingForPingResp = true;
    /* Update the time so that there is timeout. */
    globalEntryTime = MQTT_PINGRESP_TIMEOUT_MS;
    mqttStatus = MQTT_ProcessLoop( &context );

    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

void test_MQTT_ProcessLoop_HandleKeepAlive1( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t mqttStatus;
    uint32_t pingreqSize = MQTT_PACKET_PINGREQ_SIZE;

    setupTransportInterface( &transport );
    transport.recv = transportRecvNoData;
    setupNetworkBuffer( &networkBuffer );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    context.connectStatus = MQTTConnected;
    /* Verify MQTTSuccess is returned. */
    MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &pingreqSize );
    MQTT_SerializePingreq_ExpectAnyArgsAndReturn( MQTTSuccess );

    /* Set this value such that the library will be forced to send keep alive. */
    context.waitingForPingResp = false;
    context.keepAliveIntervalSec = 1;
    /* Update the time so that there is timeout. */
    globalEntryTime = MQTT_PINGRESP_TIMEOUT_MS;
    mqttStatus = MQTT_ProcessLoop( &context );

    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

void test_MQTT_ProcessLoop_HandleKeepAlive2( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t mqttStatus;

    setupTransportInterface( &transport );
    transport.recv = transportRecvNoData;
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );

    /* Set this value such that the library will be forced to send keep alive. */
    context.waitingForPingResp = false;
    context.keepAliveIntervalSec = 1;

    /* Update the time so that timeout does not occur and the ping is not sent. */
    globalEntryTime = 0;

    mqttStatus = MQTT_ProcessLoop( &context );

    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

/**
 * @brief Initialize a connected context that receives one complete QoS 0 PUBLISH
 * with the next read, one keep alive interval after the last packet was sent.
 */
static void setupKeepAliveWithIncomingPublish( MQTTContext_t * pContext,
                                               TransportInterface_t * pTransport,
                                               MQTTFixedBuffer_t * pNetworkBuffer )
{
    /* These are static since CMock reads them when the mocked functions are called. */
    static MQTTPacketInfo_t incomingPacket = { 0 };
    static MQTTPublishInfo_t publishInfo = { 0 };

    setupNetworkBuffer( pNetworkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_Init( pContext, pTransport, getTime, eventCallback, pNetworkBuffer ) );

    pContext->connectStatus = MQTTConnected;
    pContext->keepAliveIntervalSec = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;
    globalEntryTime = MQTT_ONE_SECOND_TO_MS;

    incomingPacket.type = MQTT_PACKET_TYPE_PUBLISH;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    publishInfo.qos = MQTTQoS0;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializePublish_ReturnThruPtr_pPublishInfo( &publishInfo );
    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
}

/**
 * @brief A PINGREQ must be sent when it is due, even if the read returned data.
 */
void test_MQTT_ProcessLoop_KeepAlive_DataReceived_PingDue( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t pingreqSize = MQTT_PACKET_PINGREQ_SIZE;

    setupTransportInterface( &transport );
    setupKeepAliveWithIncomingPublish( &context, &transport, &networkBuffer );

    MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &pingreqSize );
    MQTT_SerializePingreq_ExpectAnyArgsAndReturn( MQTTSuccess );

    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_ProcessLoop( &context ) );
    TEST_ASSERT_TRUE( context.waitingForPingResp );
}

/**
 * @brief No PINGREQ is sent if a packet was sent within the keep alive interval,
 * or if #MQTT_ReceiveLoop is used.
 */
void test_MQTT_ProcessLoop_KeepAlive_DataReceived_NoPing( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupKeepAliveWithIncomingPublish( &context, &transport, &networkBuffer );
    context.lastPacketTxTime = MQTT_ONE_SECOND_TO_MS;

    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_ProcessLoop( &context ) );
    TEST_ASSERT_FALSE( context.waitingForPingResp );

    memset( &context, 0x0, sizeof( context ) );
    setupKeepAliveWithIncomingPublish( &context, &transport, &networkBuffer );

    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_ReceiveLoop( &context ) );
    TEST_ASSERT_FALSE( context.waitingForPingResp );
}

/**
 * @brief The PINGRESP can still be waiting behind the received data. Thus, the
 * time to wait for it is not checked when the read returned data.
 */
void test_MQTT_ProcessLoop_KeepAlive_DataReceived_WaitingForPingResp( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupKeepAliveWithIncomingPublish( &context, &transport, &networkBuffer );
    context.waitingForPingResp = true;
    globalEntryTime = MQTT_PINGRESP_TIMEOUT_MS + 1U;

    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_ProcessLoop( &context ) );
    TEST_ASSERT_TRUE( context.waitingForPingResp );
}

/**
 * @brief A PINGRESP that is behind a PUBLISH in the same read must be handled
 * before the time to wait for it is checked.
 */
void test_MQTT_ProcessLoop_KeepAlive_DataReceived_PingRespBehindPublish( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t pingResp = { 0 };
    uint8_t buffer[ MQTT_TEST_BUFFER_LENGTH + MQTT_PACKET_PINGREQ_SIZE ] = { 0 };

    setupTransportInterface( &transport );
    setupKeepAliveWithIncomingPublish( &context, &transport, &networkBuffer );
    context.waitingForPingResp = true;
    globalEntryTime = MQTT_PINGRESP_TIMEOUT_MS + 1U;
    /* No new PINGREQ is due. */
    context.lastPacketTxTime = globalEntryTime;

    /* The read fills this buffer: the PUBLISH and two more bytes. */
    context.networkBuffer.pBuffer = buffer;
    context.networkBuffer.size = sizeof( buffer );
    pingResp.type = MQTT_PACKET_TYPE_PINGRESP;
    pingResp.headerLength = MQTT_PACKET_PINGREQ_SIZE;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &pingResp );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );

    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_ProcessLoop( &context ) );
    TEST_ASSERT_FALSE( context.waitingForPingResp );
}

/**
 * @brief A due PINGREQ is sent before the next packet of the same read is handled,
 * since the application callback can take a long time for each packet.
 */
void test_MQTT_ProcessLoop_KeepAlive_DataReceived_PingBetweenPackets( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    uint32_t pingreqSize = MQTT_PACKET_PINGREQ_SIZE;
    uint8_t buffer[ 2 * MQTT_TEST_BUFFER_LENGTH ] = { 0 };

    setupTransportInterface( &transport );
    setupKeepAliveWithIncomingPublish( &context, &transport, &networkBuffer );

    /* The read fills this buffer: two PUBLISH packets. */
    context.networkBuffer.pBuffer = buffer;
    context.networkBuffer.size = sizeof( buffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBLISH;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    publishInfo.qos = MQTTQoS0;

    /* The mocks check the order of the calls. */
    MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &pingreqSize );
    MQTT_SerializePingreq_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializePublish_ReturnThruPtr_pPublishInfo( &publishInfo );
    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );

    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_ProcessLoop( &context ) );
    TEST_ASSERT_TRUE( context.waitingForPingResp );
}

/**
 * @brief No PINGREQ is sent if the received packet could not be handled. The
 * error of the packet is returned.
 */
void test_MQTT_ProcessLoop_KeepAlive_DataReceived_CallbackFails( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupKeepAliveWithIncomingPublish( &context, &transport, &networkBuffer );
    context.appCallback = eventCallbackFail;

    TEST_ASSERT_EQUAL( MQTTEventCallbackFailed, MQTT_ProcessLoop( &context ) );
    TEST_ASSERT_FALSE( context.waitingForPingResp );
}

/**
 * @brief The error is returned if the PINGREQ cannot be sent after data was received.
 */
void test_MQTT_ProcessLoop_KeepAlive_DataReceived_PingFails( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t pingreqSize = MQTT_PACKET_PINGREQ_SIZE;

    setupTransportInterface( &transport );
    transport.send = transportSendFailure;
    setupKeepAliveWithIncomingPublish( &context, &transport, &networkBuffer );

    MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &pingreqSize );
    MQTT_SerializePingreq_ExpectAnyArgsAndReturn( MQTTSuccess );

    TEST_ASSERT_EQUAL( MQTTSendFailed, MQTT_ProcessLoop( &context ) );
}

/**
 * @brief A PINGREQ must be sent when it is due, even if the read returned only a
 * part of a packet. The application still has to call the loop again.
 */
void test_MQTT_ProcessLoop_KeepAlive_DataReceived_PartialPacket( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t pingreqSize = MQTT_PACKET_PINGREQ_SIZE;

    setupTransportInterface( &transport );
    transport.recv = transportRecvOneByte;
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer ) );

    context.connectStatus = MQTTConnected;
    context.keepAliveIntervalSec = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;
    globalEntryTime = MQTT_ONE_SECOND_TO_MS;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTNeedMoreBytes );
    MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &pingreqSize );
    MQTT_SerializePingreq_ExpectAnyArgsAndReturn( MQTTSuccess );

    TEST_ASSERT_EQUAL( MQTTNeedMoreBytes, MQTT_ProcessLoop( &context ) );
    TEST_ASSERT_TRUE( context.waitingForPingResp );
}

void test_MQTT_ProcessLoop_RecvFailed( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t mqttStatus;

    setupTransportInterface( &transport );
    transport.recv = transportRecvFailure;
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );

    mqttStatus = MQTT_ProcessLoop( &context );

    TEST_ASSERT_EQUAL( MQTTRecvFailed, mqttStatus );
}

void test_MQTT_ProcessLoop_RecvFailed_disconnected( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTStatus_t mqttStatus;

    setupTransportInterface( &transport );
    transport.recv = transportRecvFailure;
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );

    mqttStatus = MQTT_ProcessLoop( &context );

    TEST_ASSERT_EQUAL( MQTTRecvFailed, mqttStatus );
}

void test_MQTT_ReceiveLoop_KeepAliveACK( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTStatus_t mqttStatus;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.networkBuffer.size = MQTT_TEST_BUFFER_LENGTH;

    incomingPacket.type = MQTT_PACKET_TYPE_PINGRESP;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );

    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );

    mqttStatus = MQTT_ReceiveLoop( &context );

    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

void test_MQTT_ProcessLoop_discardPacket_second_recv_fail( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTStatus_t mqttStatus;

    setupTransportInterface( &transport );
    transport.recv = transportRecvOneSuccessOneFail;
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    context.connectStatus = MQTTConnected;
    context.networkBuffer.size = 20;

    incomingPacket.type = currentPacketType;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );

    mqttStatus = MQTT_ProcessLoop( &context );

    TEST_ASSERT_EQUAL( MQTTRecvFailed, mqttStatus );
}

/**
 * @brief This test case covers one call to the private method,
 * handleIncomingPublish(...),
 * that result in the process loop returning successfully.
 */
void test_MQTT_ProcessLoop_handleIncomingPublish_Happy_Path1( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };
    MQTTPubAckInfo_t pIncomingCallback[ 10 ];
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTTPublishInfo_t publishInfo = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback2, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context, NULL, 0, pIncomingCallback, 10, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;

    context.connectStatus = MQTTConnected;

    modifyIncomingPacketStatus = MQTTSuccess;

    /* Assume QoS = 1 so that a PUBACK will be sent after receiving PUBLISH.
     * That is, expectProcessLoopCalls will take on the following parameters:
     * incomingPublish=true and stateAfterDeserialize=MQTTPubAckSend. */
    currentPacketType = MQTT_PACKET_TYPE_PUBLISH;
    /* Set expected return values during the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubAckSend;
    expectParams.stateAfterSerialize = MQTTPublishDone;
    expectParams.incomingPublish = true;
    publishInfo.qos = MQTTQoS1;
    expectParams.pPubInfo = &publishInfo;
    expectParams.willReasonCodeBeSet = true;
    expectParams.willSendPropsBeSet = true;
    expectProcessLoopCalls( &context, &expectParams );
}

/**
 * @brief This test case covers one call to the private method,
 * handleIncomingPublish(...),
 * that result in the process loop returning successfully.
 */
void test_MQTT_ProcessLoop_handleIncomingPublish_Happy_Path2( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };
    MQTTPubAckInfo_t pIncomingPublish[ 10 ];
    uint8_t ackPropsBuf[ 500 ];
    MQTTPublishInfo_t publishInfo = { 0 };
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback2, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context, NULL, 0, pIncomingPublish, 10, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;

    context.connectStatus = MQTTConnected;

    modifyIncomingPacketStatus = MQTTSuccess;

    /* Assume QoS = 2 so that a PUBREC will be sent after receiving PUBLISH.
     * That is, expectProcessLoopCalls will take on the following parameters:
     * incomingPublish=true and stateAfterDeserialize=MQTTPubRecSend. */
    currentPacketType = MQTT_PACKET_TYPE_PUBLISH;
    /* Set expected return values during the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubRecSend;
    expectParams.stateAfterSerialize = MQTTPubRelPending;
    expectParams.incomingPublish = true;
    publishInfo.qos = MQTTQoS1;
    expectParams.pPubInfo = &publishInfo;
    expectParams.willReasonCodeBeSet = true;
    expectParams.willSendPropsBeSet = true;
    expectProcessLoopCalls( &context, &expectParams );
}

/**
 * @brief This test case covers one call to the private method,
 * handleIncomingPublish(...),
 * that result in the process loop returning successfully.
 */
void test_MQTT_ProcessLoop_handleIncomingPublish_Happy_Path3( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPublishInfo_t pubInfo = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( &context,
                            &transport,
                            getTime,
                            eventCallback,
                            &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &context,
                          &outgoingRecords, 4,
                          &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;

    context.connectStatus = MQTTConnected;

    modifyIncomingPacketStatus = MQTTSuccess;

    /* Duplicate QoS1 publish received.
     * expectProcessLoopCalls will take on the following parameters:
     * incomingPublish=true, stateAfterDeserialize=MQTTPubAckSend,
     * updateStateStatus=MQTTStateCollision and pPubInfo is passed with
     * dup flag set. The event callback should not be invoked. */
    currentPacketType = MQTT_PACKET_TYPE_PUBLISH;
    pubInfo.dup = true;
    pubInfo.qos = MQTTQoS2;
    isEventCallbackInvoked = false;
    /* Set expected return values during the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubAckSend;
    expectParams.updateStateStatus = MQTTStateCollision;
    expectParams.stateAfterSerialize = MQTTPublishDone;
    expectParams.deserializeStatus = MQTTSuccess;
    expectParams.incomingPublish = true;
    expectParams.pPubInfo = &pubInfo;
    expectProcessLoopCalls( &context, &expectParams );
    TEST_ASSERT_FALSE( isEventCallbackInvoked );
}

/**
 * @brief This test case covers one call to the private method,
 * handleIncomingPublish(...),
 * that result in the process loop returning successfully.
 */
void test_MQTT_ProcessLoop_handleIncomingPublish_Happy_Path4( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };
    MQTTPubAckInfo_t pIncomingPublish[ 10 ];
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTTPublishInfo_t publishInfo = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback2, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context, NULL, 0, pIncomingPublish, 10, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;

    context.connectStatus = MQTTConnected;

    modifyIncomingPacketStatus = MQTTSuccess;

    /* Duplicate QoS2 publish received.
     * expectProcessLoopCalls will take on the following parameters:
     * incomingPublish=true, stateAfterDeserialize=MQTTPubRecSend,
     * updateStateStatus=MQTTStateCollision and pPubInfo is passed with
     * dup flag set. The event callback should not be invoked. */
    currentPacketType = MQTT_PACKET_TYPE_PUBLISH;
    isEventCallbackInvoked = false;
    /* Only changes are for QoS 2, no need to reset. */
    expectParams.stateAfterDeserialize = MQTTPubRecSend;
    expectParams.stateAfterSerialize = MQTTPubRelPending;
    expectParams.incomingPublish = true;
    expectParams.updateStateStatus = MQTTStateCollision;
    publishInfo.qos = MQTTQoS2;
    expectParams.pPubInfo = &publishInfo;
    expectProcessLoopCalls( &context, &expectParams );
    TEST_ASSERT_FALSE( isEventCallbackInvoked );
}

/**
 * @brief This test case covers one call to the private method,
 * handleIncomingPublish(...),
 * that result in the process loop returning successfully.
 */
void test_MQTT_ProcessLoop_handleIncomingPublish_Happy_Path5( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };
    MQTTPubAckInfo_t pIncomingPublish[ 10 ];
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTTPublishInfo_t publishInfo = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context, NULL, 0, pIncomingPublish, 10, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;

    context.connectStatus = MQTTConnected;

    modifyIncomingPacketStatus = MQTTSuccess;

    /* A publish is received when already a state record exists, but dup
     * flag is not set. */
    currentPacketType = MQTT_PACKET_TYPE_PUBLISH;
    isEventCallbackInvoked = false;
    expectParams.incomingPublish = true;
    expectParams.updateStateStatus = MQTTStateCollision;
    expectParams.stateAfterDeserialize = MQTTPubAckSend;
    expectParams.stateAfterSerialize = MQTTPublishDone;
    /* QoS1 publish will be forwarded to the application regardless of whether it is duplicate. */
    publishInfo.qos = MQTTQoS2;
    expectParams.pPubInfo = &publishInfo;
    /* No loop statuses have changed from before. */
    expectProcessLoopCalls( &context, &expectParams );
    TEST_ASSERT_FALSE( isEventCallbackInvoked );
}

/**
 * @brief This test case covers one call to the private method,
 * handleIncomingPublish(...),
 * that result in the process loop returning successfully.
 */
void test_MQTT_ProcessLoop_handleIncomingPublish_Happy_Path6( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };
    MQTTPubAckInfo_t pIncomingPublish[ 10 ];
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTTPublishInfo_t publishInfo = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback2, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context, NULL, 0, pIncomingPublish, 10, ackPropsBuf, ackPropsBufLength );
    MQTTPropBuilder_t ackPropsBuffer;
    ackPropsBuffer.pBuffer = ackPropsBuf;
    ackPropsBuffer.bufferLength = ackPropsBufLength;
    context.ackPropsBuffer = ackPropsBuffer;
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    modifyIncomingPacketStatus = MQTTSuccess;

    /* Duplicate QoS2 publish received with no collision.
     * expectProcessLoopCalls will take on the following parameters:
     * incomingPublish=true, stateAfterDeserialize=MQTTPubRecSend,
     * updateStateStatus=MQTTSuccess and pPubInfo is passed with
     * dup flag set. The event callback should be invoked. */
    currentPacketType = MQTT_PACKET_TYPE_PUBLISH;
    isEventCallbackInvoked = false;
    expectParams.incomingPublish = true;
    /* The only expect parameter to change is the update status. */
    expectParams.updateStateStatus = MQTTSuccess;
    expectParams.stateAfterDeserialize = MQTTPubAckSend;
    expectParams.stateAfterSerialize = MQTTPublishDone;
    publishInfo.qos = MQTTQoS1;
    expectParams.pPubInfo = &publishInfo;
    expectParams.willReasonCodeBeSet = true;
    expectParams.willSendPropsBeSet = true;
    expectProcessLoopCalls( &context, &expectParams );
    TEST_ASSERT_TRUE( isEventCallbackInvoked );
}

/**
 * @brief This test case covers one call to the private method,
 * handleIncomingPublish(...),
 * that result in the process loop returning successfully.
 */
void test_MQTT_ProcessLoop_handleIncomingPublish_Happy_Path7( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };
    MQTTPubAckInfo_t pIncomingPublish[ 10 ];
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTTPublishInfo_t publishInfo = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context, NULL, 0, pIncomingPublish, 10, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;

    context.connectStatus = MQTTConnected;

    modifyIncomingPacketStatus = MQTTSuccess;

    /* A publish is received when already a state record exists, but dup
     * flag is not set. */
    currentPacketType = MQTT_PACKET_TYPE_PUBLISH;
    isEventCallbackInvoked = false;
    expectParams.incomingPublish = true;
    expectParams.updateStateStatus = MQTTStateCollision;
    expectParams.stateAfterDeserialize = MQTTPubAckSend;
    expectParams.stateAfterSerialize = MQTTPublishDone;
    /* QoS1 publish will be forwarded to the application regardless of whether it is duplicate. */
    publishInfo.qos = MQTTQoS1;
    expectParams.pPubInfo = &publishInfo;
    /* No loop statuses have changed from before. */
    expectProcessLoopCalls( &context, &expectParams );
    TEST_ASSERT_TRUE( isEventCallbackInvoked );
}

/**
 * @brief This test case covers all calls to the private method,
 * handleIncomingPublish(...),
 * that result in the process loop returning an error.
 */
void test_MQTT_ProcessLoop_handleIncomingPublish_Error_Paths( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback2, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_InitStatefulQoS( &context,
                          &outgoingRecords, 4,
                          &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );

    modifyIncomingPacketStatus = MQTTSuccess;

    /* Verify that an error is propagated when deserialization fails by returning
     * MQTTBadResponse. Any parameters beyond that are actually irrelevant
     * because they are only used as return values for non-expected calls. */
    currentPacketType = MQTT_PACKET_TYPE_PUBLISH;
    /* Set expected return values during the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.deserializeStatus = MQTTBadResponse;
    expectParams.updateStateStatus = MQTTIllegalState;
    expectParams.serializeStatus = MQTTBadResponse;
    expectParams.processLoopStatus = MQTTBadResponse;
    expectParams.incomingPublish = true;
    expectProcessLoopCalls( &context, &expectParams );

    /* A publish is received and dup flag is set, but state update failed. */
    publishInfo.dup = true;
    publishInfo.qos = MQTTQoS2;
    currentPacketType = MQTT_PACKET_TYPE_PUBLISH;
    isEventCallbackInvoked = false;
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubAckSend;
    expectParams.updateStateStatus = MQTTIllegalState;
    expectParams.processLoopStatus = MQTTIllegalState;
    expectParams.incomingPublish = true;
    expectParams.pPubInfo = &publishInfo;
    /* The other loop parameter fields are irrelevant. */
    expectProcessLoopCalls( &context, &expectParams );

    TEST_ASSERT_FALSE( isEventCallbackInvoked );
}

/**
 * @brief This test checks that the ProcessLoop API function is able to
 * support receiving an entire incoming MQTT packet over the network when
 * the transport recv function only reads less than requested bytes at a
 * time, and the timeout passed to the API is "0ms".
 */
void test_MQTT_ProcessLoop_Zero_Duration_And_Partial_Network_Read( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    setupNetworkBuffer( &networkBuffer );

    transport.send = transportSendSuccess;

    /* Set the transport recv function for the test to the mock function that represents
     * partial read of data from network (i.e. less than requested number of bytes)
     * at a time. */
    transport.recv = transportRecvOneByte;

    /* Initialize the context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    /* Set flag required for configuring behavior of expectProcessLoopCalls()
     * helper function. */
    modifyIncomingPacketStatus = MQTTNoDataAvailable;

    /* Test the ProcessLoop() call with zero duration timeout to verify that it
     * will be able to support reading the packet over network over multiple calls to
     * the transport receive function. */
    expectParams.timeoutMs = MQTT_NO_TIMEOUT_MS;

    /* Test with an incoming PUBLISH packet whose payload is read only one byte
     * per call to the transport recv function. */
    currentPacketType = MQTT_PACKET_TYPE_PUBLISH;
    /* Set expected return values during the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubAckSend;
    expectParams.stateAfterSerialize = MQTTPublishDone;
    expectParams.incomingPublish = true;
    expectParams.processLoopStatus = MQTTNeedMoreBytes;
    expectParams.updateStateStatus = MQTTNeedMoreBytes;
    expectProcessLoopCalls( &context, &expectParams );
}

/**
 * @brief This test case covers all calls to the private method,
 * handleIncomingAck(...),
 * that result in the process loop returning successfully.
 */
void test_MQTT_ProcessLoop_handleIncomingAck_Happy_Paths( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback2, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    modifyIncomingPacketStatus = MQTTSuccess;

    /* Mock the receiving of a PUBACK packet type and expect the appropriate
     * calls made from the process loop. */
    currentPacketType = MQTT_PACKET_TYPE_PUBACK;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPublishDone;
    expectParams.stateAfterSerialize = MQTTPublishDone;
    expectProcessLoopCalls( &context, &expectParams );

    /* Mock the receiving of a PUBREC packet type and expect the appropriate
     * calls made from the process loop. */
    currentPacketType = MQTT_PACKET_TYPE_PUBREC;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    expectParams.stateAfterSerialize = MQTTPubCompPending;
    expectParams.willReasonCodeBeSet = true;
    expectProcessLoopCalls( &context, &expectParams );

    /* Mock the receiving of a PUBREL packet type and expect the appropriate
     * calls made from the process loop. */
    currentPacketType = MQTT_PACKET_TYPE_PUBREL;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubCompSend;
    expectParams.stateAfterSerialize = MQTTPublishDone;
    expectParams.willReasonCodeBeSet = true;
    expectProcessLoopCalls( &context, &expectParams );

    /* Duplicate PUBREL, but no record exists. */
    currentPacketType = MQTT_PACKET_TYPE_PUBREL;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTStateNull;
    expectParams.updateStateStatus = MQTTBadParameter;
    expectParams.processLoopStatus = MQTTBadParameter;
    expectProcessLoopCalls( &context, &expectParams );

    /* Mock the receiving of a PUBCOMP packet type and expect the appropriate
     * calls made from the process loop. */
    currentPacketType = MQTT_PACKET_TYPE_PUBCOMP;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPublishDone;
    expectParams.stateAfterSerialize = MQTTPublishDone;
    expectProcessLoopCalls( &context, &expectParams );
}

void test_MQTT_ProcessLoop_handleIncomingAck_Happy_Paths5( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    modifyIncomingPacketStatus = MQTTSuccess;

    /* Mock the receiving of a PINGRESP packet type and expect the appropriate
     * calls made from the process loop. */
    currentPacketType = MQTT_PACKET_TYPE_PINGRESP;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectProcessLoopCalls( &context, &expectParams );

    /* Mock the receiving of a SUBACK packet type and expect the appropriate
     * calls made from the process loop. */
    currentPacketType = MQTT_PACKET_TYPE_SUBACK;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectProcessLoopCalls( &context, &expectParams );

    /* Verify that process loop is successful and the callback is invoked when
     * SUBACK indicates server refusal of one or more topic filters. The
     * deserializer now treats rejections as successful deserialization; the
     * application inspects per-topic reason codes in the callback. */
    currentPacketType = MQTT_PACKET_TYPE_SUBACK;
    isEventCallbackInvoked = false;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectProcessLoopCalls( &context, &expectParams );
    TEST_ASSERT_TRUE( isEventCallbackInvoked );

    /* Mock the receiving of an UNSUBACK packet type and expect the appropriate
     * calls made from the process loop. */
    currentPacketType = MQTT_PACKET_TYPE_UNSUBACK;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectProcessLoopCalls( &context, &expectParams );
}

/**
 * @brief This test case covers all calls to the private method,
 * handleIncomingAck(...),
 * that result in the process loop returning successfully.
 */
void test_MQTT_ProcessLoop_handleIncomingAck_Clear_Publish_Copies( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback2, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context,
                                       &outgoingRecords, 4,
                                       &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );

    mqttStatus = MQTT_InitRetransmits( &context, publishStoreCallbackSuccess,
                                       publishRetrieveCallbackSuccess,
                                       publishClearCallback );

    context.connectStatus = MQTTConnected;

    modifyIncomingPacketStatus = MQTTSuccess;

    /* Mock the receiving of a PUBACK packet type and expect the appropriate
     * calls made from the process loop. */
    currentPacketType = MQTT_PACKET_TYPE_PUBACK;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPublishDone;
    expectParams.stateAfterSerialize = MQTTPublishDone;
    expectProcessLoopCalls( &context, &expectParams );

    /* Mock the receiving of a PUBREC packet type and expect the appropriate
     * calls made from the process loop. */
    currentPacketType = MQTT_PACKET_TYPE_PUBREC;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    expectParams.stateAfterSerialize = MQTTPubCompPending;
    expectParams.willReasonCodeBeSet = true;
    expectParams.willSendPropsBeSet = true;
    expectProcessLoopCalls( &context, &expectParams );

    context.clearFunction = publishClearCallback;

    /* Mock the receiving of a PUBACK packet type and expect the appropriate
     * calls made from the process loop. */
    currentPacketType = MQTT_PACKET_TYPE_PUBACK;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPublishDone;
    expectParams.stateAfterSerialize = MQTTPublishDone;
    expectProcessLoopCalls( &context, &expectParams );

    /* Mock the receiving of a PUBREC packet type and expect the appropriate
     * calls made from the process loop. */
    currentPacketType = MQTT_PACKET_TYPE_PUBREC;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    expectParams.stateAfterSerialize = MQTTPubCompPending;
    expectParams.willReasonCodeBeSet = true;
    expectParams.willSendPropsBeSet = true;
    expectProcessLoopCalls( &context, &expectParams );
}


/**
 * @brief This test case covers all calls to the private method,
 * handleIncomingAck(...),
 * that result in the process loop returning an error.
 */

void test_MQTT_ProcessLoop_handleIncomingAck_Error_Paths( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    modifyIncomingPacketStatus = MQTTSuccess;

    /* Verify that MQTTBadResponse is propagated when deserialization fails upon
     * receiving an unknown packet type. */
    currentPacketType = MQTT_PACKET_TYPE_INVALID;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.deserializeStatus = MQTTBadResponse;
    expectParams.processLoopStatus = MQTTBadResponse;
    expectProcessLoopCalls( &context, &expectParams );

    /* Verify that MQTTSendFailed is propagated when receiving a PUBREC
     * then failing when serializing a PUBREL to send in response. */
    currentPacketType = MQTT_PACKET_TYPE_PUBREC;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    expectParams.serializeStatus = MQTTNoMemory;
    expectParams.stateAfterSerialize = MQTTStateNull;
    expectParams.processLoopStatus = MQTTNoMemory;
    expectProcessLoopCalls( &context, &expectParams );

    /* Verify that MQTTStatusNotConnected propagated when receiving a any ACK,
     * here PUBREC but the connection status is MQTTNotConnected. */
    context.connectStatus = MQTTNotConnected;
    currentPacketType = MQTT_PACKET_TYPE_PUBREC;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    expectParams.stateAfterSerialize = MQTTPubCompPending;
    expectParams.serializeStatus = MQTTSuccess;
    expectParams.processLoopStatus = MQTTStatusNotConnected;
    context.connectStatus = MQTTNotConnected;
    expectProcessLoopCalls( &context, &expectParams );
    context.connectStatus = MQTTConnected;

    /* Verify that MQTTStatusNotConnected propagated when receiving a any ACK,
     * here PUBREC but the connection status is MQTTNotConnected. */
    currentPacketType = MQTT_PACKET_TYPE_PUBREC;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    expectParams.stateAfterSerialize = MQTTPubCompPending;
    expectParams.serializeStatus = MQTTSuccess;
    expectParams.processLoopStatus = MQTTStatusDisconnectPending;
    context.connectStatus = MQTTDisconnectPending;
    expectProcessLoopCalls( &context, &expectParams );
    context.connectStatus = MQTTConnected;

    /* Verify that MQTTBadResponse is propagated when deserialization fails upon
     * receiving a PUBACK. */
    currentPacketType = MQTT_PACKET_TYPE_PUBACK;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.deserializeStatus = MQTTBadResponse;
    expectParams.stateAfterDeserialize = MQTTStateNull;
    expectParams.processLoopStatus = MQTTBadResponse;
    /* The other loop parameter fields are irrelevant. */
    expectProcessLoopCalls( &context, &expectParams );

    /* Verify that MQTTBadResponse is propagated when deserialization fails upon
     * receiving a PINGRESP. */
    currentPacketType = MQTT_PACKET_TYPE_PINGRESP;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.deserializeStatus = MQTTBadResponse;
    expectParams.stateAfterDeserialize = MQTTStateNull;
    expectParams.processLoopStatus = MQTTBadResponse;
    /* The other loop parameter fields are irrelevant. */
    expectProcessLoopCalls( &context, &expectParams );

    /* Verify that MQTTBadResponse is propagated when deserialization fails upon
     * receiving a SUBACK. */
    currentPacketType = MQTT_PACKET_TYPE_SUBACK;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.deserializeStatus = MQTTBadResponse;
    expectParams.processLoopStatus = MQTTBadResponse;
    /* The other loop parameter fields are irrelevant. */
    expectProcessLoopCalls( &context, &expectParams );

    /* Verify that MQTTIllegalState is returned if MQTT_UpdateStateAck(...)
     * provides an unknown state such as MQTTStateNull to sendPublishAcks(...). */
    currentPacketType = MQTT_PACKET_TYPE_PUBREC;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    expectParams.stateAfterSerialize = MQTTStateNull;
    expectParams.processLoopStatus = MQTTIllegalState;
    expectProcessLoopCalls( &context, &expectParams );
}

void test_MQTT_ProcessLoop_handleIncomingAck_Error_PathsWithProperties( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback2, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context,
                                       &outgoingRecords, 4,
                                       &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    context.connectStatus = MQTTConnected;
    modifyIncomingPacketStatus = MQTTSuccess;

    /* Verify that MQTTBadResponse is propagated when deserialization fails upon
     * receiving an unknown packet type. */
    currentPacketType = MQTT_PACKET_TYPE_INVALID;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.deserializeStatus = MQTTBadResponse;
    expectParams.processLoopStatus = MQTTBadResponse;
    expectProcessLoopCalls( &context, &expectParams );

    /* Verify that MQTTStatusNotConnected propagated when receiving any ACK,
     * here PUBREC but the connection status is MQTTNotConnected. */
    context.connectStatus = MQTTNotConnected;
    currentPacketType = MQTT_PACKET_TYPE_PUBREC;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    expectParams.stateAfterSerialize = MQTTPubCompPending;
    expectParams.serializeStatus = MQTTSuccess;
    expectParams.processLoopStatus = MQTTStatusNotConnected;
    context.connectStatus = MQTTNotConnected;
    expectParams.willReasonCodeBeSet = true;
    expectParams.willSendPropsBeSet = true;
    expectProcessLoopCalls( &context, &expectParams );


    context.connectStatus = MQTTNotConnected;
    currentPacketType = MQTT_PACKET_TYPE_PUBREC;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    expectParams.stateAfterSerialize = MQTTPubCompPending;
    expectParams.serializeStatus = MQTTSuccess;
    expectParams.processLoopStatus = MQTTStatusNotConnected;
    context.connectStatus = MQTTNotConnected;
    expectParams.willReasonCodeBeSet = true;
    expectParams.willSendPropsBeSet = true;
    expectProcessLoopCalls( &context, &expectParams );
    context.connectStatus = MQTTConnected;

    /* Verify that MQTTStatusNotConnected propagated when receiving any ACK,
     * here PUBREC but the connection status is MQTTNotConnected. */
    currentPacketType = MQTT_PACKET_TYPE_PUBREC;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    expectParams.stateAfterSerialize = MQTTPubCompPending;
    expectParams.serializeStatus = MQTTSuccess;
    expectParams.processLoopStatus = MQTTStatusDisconnectPending;
    context.connectStatus = MQTTDisconnectPending;
    expectParams.willReasonCodeBeSet = true;
    expectParams.willSendPropsBeSet = true;
    expectProcessLoopCalls( &context, &expectParams );
    context.connectStatus = MQTTConnected;

    /* Verify that MQTTBadResponse is propagated when deserialization fails upon
     * receiving a PUBACK. */
    currentPacketType = MQTT_PACKET_TYPE_PUBACK;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.deserializeStatus = MQTTBadResponse;
    expectParams.stateAfterDeserialize = MQTTStateNull;
    expectParams.processLoopStatus = MQTTBadResponse;
    /* The other loop parameter fields are irrelevant. */
    expectProcessLoopCalls( &context, &expectParams );

    /* Verify that MQTTBadResponse is propagated when deserialization fails upon
     * receiving a PINGRESP. */
    currentPacketType = MQTT_PACKET_TYPE_PINGRESP;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.deserializeStatus = MQTTBadResponse;
    expectParams.stateAfterDeserialize = MQTTStateNull;
    expectParams.processLoopStatus = MQTTBadResponse;
    /* The other loop parameter fields are irrelevant. */
    expectProcessLoopCalls( &context, &expectParams );

    /* Verify that MQTTBadResponse is propagated when deserialization fails upon
     * receiving a SUBACK. */
    currentPacketType = MQTT_PACKET_TYPE_SUBACK;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.deserializeStatus = MQTTBadResponse;
    expectParams.processLoopStatus = MQTTBadResponse;
    /* The other loop parameter fields are irrelevant. */
    expectProcessLoopCalls( &context, &expectParams );

    /* Verify that MQTTIllegalState is returned if MQTT_UpdateStateAck(...)
     * provides an unknown state such as MQTTStateNull to sendPublishAcks(...). */
    currentPacketType = MQTT_PACKET_TYPE_PUBREC;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    expectParams.stateAfterSerialize = MQTTStateNull;
    expectParams.processLoopStatus = MQTTIllegalState;
    expectParams.willReasonCodeBeSet = true;
    expectParams.willSendPropsBeSet = true;
    expectProcessLoopCalls( &context, &expectParams );
}

void test_MQTT_ProcessLoop_handleIncomingAck_InvalidReasonCode( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallbackInvalidRC, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context,
                                       &outgoingRecords, 4,
                                       &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );

    context.connectStatus = MQTTConnected;

    context.waitingForPingResp = false;
    context.keepAliveIntervalSec = 0;
    expectParams.incomingPublish = false;
    expectParams.updateStateStatus = MQTTSuccess;
    expectParams.processLoopStatus = MQTTSuccess;
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    /* Set expected return values in the loop. All success. */
    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;


    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );

    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( expectParams.updateStateStatus );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &expectParams.stateAfterDeserialize );

    MQTT_ValidatePublishAckProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}

/**
 * @brief This test case covers all calls to the private method,
 * handleKeepAlive(...),
 * that result in the process loop returning successfully.
 */
void test_MQTT_ProcessLoop_handleKeepAlive_Happy_Paths1( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    resetProcessLoopParams( &expectParams );
    setupNetworkBuffer( &networkBuffer );
    setupTransportInterface( &transport );

    modifyIncomingPacketStatus = MQTTNoDataAvailable;
    globalEntryTime = MQTT_ONE_SECOND_TO_MS;

    /* Coverage for the branch path where keep alive interval is 0. */
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    context.waitingForPingResp = false;
    context.keepAliveIntervalSec = 0;
    expectParams.incomingPublish = false;
    expectParams.updateStateStatus = MQTTSuccess;
    expectParams.processLoopStatus = MQTTSuccess;
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    /* Set expected return values in the loop. All success. */
    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;


    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );

    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( expectParams.updateStateStatus );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &expectParams.stateAfterDeserialize );

    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );

    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( expectParams.updateStateStatus );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &expectParams.stateAfterDeserialize );

    mqttStatus = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

/**
 * @brief This test case covers all calls to the private method,
 * handleKeepAlive(...),
 * that result in the process loop returning successfully.
 */
void test_MQTT_ProcessLoop_handleKeepAlive_Happy_Paths2( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    setupNetworkBuffer( &networkBuffer );
    setupTransportInterface( &transport );
    resetProcessLoopParams( &expectParams );

    modifyIncomingPacketStatus = MQTTNoDataAvailable;
    globalEntryTime = MQTT_ONE_SECOND_TO_MS;

    /* Coverage for the branch path where keep alive interval is 0. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    /* Coverage for the branch path where keep alive interval is greater than 0,
     * and the interval has not expired. PINGREQ should not be sent. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    context.keepAliveIntervalSec = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;
    context.lastPacketTxTime = getTime();
    /* Set expected return values in the loop. All success. */

    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    incomingPacket.type = MQTT_PACKET_TYPE_PUBACK;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );

    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( expectParams.updateStateStatus );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &expectParams.stateAfterDeserialize );

    mqttStatus = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

/**
 * @brief This test case covers all calls to the private method,
 * handleKeepAlive(...),
 * that result in the process loop returning successfully.
 */
void test_MQTT_ProcessLoop_handleKeepAlive_Happy_Paths3( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    resetProcessLoopParams( &expectParams );
    setupNetworkBuffer( &networkBuffer );
    setupTransportInterface( &transport );

    modifyIncomingPacketStatus = MQTTNoDataAvailable;
    globalEntryTime = MQTT_ONE_SECOND_TO_MS;

    /* Coverage for the branch path where keep alive interval is 0. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    /* Coverage for the branch path where PINGRESP timeout interval hasn't expired. */
    context.waitingForPingResp = true;
    context.keepAliveIntervalSec = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;
    context.lastPacketTxTime = MQTT_ONE_SECOND_TO_MS;
    context.pingReqSendTimeMs = MQTT_ONE_SECOND_TO_MS;
    /* Set expected return values in the loop. All success. */


    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );

    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( expectParams.updateStateStatus );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &expectParams.stateAfterDeserialize );

    mqttStatus = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

/**
 * @brief This test case covers all calls to the private method,
 * handleKeepAlive(...),
 * that result in the process loop returning successfully.
 */
void test_MQTT_ProcessLoop_handleKeepAlive_Happy_Paths4( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    resetProcessLoopParams( &expectParams );
    setupNetworkBuffer( &networkBuffer );
    setupTransportInterface( &transport );

    modifyIncomingPacketStatus = MQTTNoDataAvailable;
    globalEntryTime = MQTT_ONE_SECOND_TO_MS;

    /* Coverage for the branch path where keep alive interval is 0. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.waitingForPingResp = false;
    context.keepAliveIntervalSec = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;
    context.lastPacketTxTime = 0;
    /* Set expected return values in the loop. All success. */

    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );

    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );


    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( expectParams.updateStateStatus );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &expectParams.stateAfterDeserialize );

    mqttStatus = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

/**
 * @brief This test case covers all calls to the private method,
 * handleKeepAlive(...),
 * that result in the process loop returning an error.
 */
void test_MQTT_ProcessLoop_handleKeepAlive_Error_Paths1( void )
{
    MQTTStatus_t mqttStatus = { 0 };
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    setupNetworkBuffer( &networkBuffer );
    setupTransportInterface( &transport );
    transport.writev = transportWritevSuccess;
    transport.recv = transportRecvNoData;

    globalEntryTime = MQTT_PINGRESP_TIMEOUT_MS + 1;

    /* Coverage for the branch path where PINGRESP timeout interval has expired. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.keepAliveIntervalSec = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;
    context.lastPacketTxTime = 0;
    context.lastPacketRxTime = 0;
    context.pingReqSendTimeMs = 0;
    context.waitingForPingResp = true;

    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    expectParams.processLoopStatus = MQTTKeepAliveTimeout;

    mqttStatus = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL( MQTTKeepAliveTimeout, mqttStatus );
}

/**
 * @brief This test case covers all calls to the private method,
 * handleKeepAlive(...),
 * that result in the process loop returning an error.
 */
void test_MQTT_ProcessLoop_handleKeepAlive_Error_Paths2( void )
{
    MQTTStatus_t mqttStatus = { 0 };
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    modifyIncomingPacketStatus = MQTTNoDataAvailable;
    globalEntryTime = MQTT_PINGRESP_TIMEOUT_MS + 1;

    /* Coverage for the branch path where PINGRESP timeout interval has expired. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.keepAliveIntervalSec = PACKET_TX_TIMEOUT_MS + 1;
    context.lastPacketTxTime = 0;
    context.lastPacketRxTime = 0;
    context.pingReqSendTimeMs = 0;
    context.waitingForPingResp = false;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );

    expectParams.processLoopStatus = MQTTKeepAliveTimeout;

    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    currentPacketType = MQTT_PACKET_TYPE_PINGRESP;
    incomingPacket.type = currentPacketType;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTNoDataAvailable );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );

    mqttStatus = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

/**
 * @brief This test case covers all calls to the private method,
 * handleKeepAlive(...),
 * that result in the process loop returning an error.
 */
void test_MQTT_ProcessLoop_handleKeepAlive_Error_Paths3( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    transport.recv = transportRecvNoData;

    modifyIncomingPacketStatus = MQTTNoDataAvailable;
    globalEntryTime = MQTT_PINGRESP_TIMEOUT_MS + 1;

    /* Coverage for the branch path where PINGRESP timeout interval has expired. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    globalEntryTime = PACKET_RX_TIMEOUT_MS + 1;
    context.keepAliveIntervalSec = 0;
    context.lastPacketTxTime = 0;
    context.lastPacketRxTime = 0;
    context.pingReqSendTimeMs = 0;
    context.waitingForPingResp = false;
    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );
    uint32_t packetSize = MQTT_PACKET_PINGREQ_SIZE;
    MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_SerializePingreq_ExpectAnyArgsAndReturn( MQTTSuccess );

    mqttStatus = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

/**
 * @brief This test case covers all calls to the private method,
 * handleKeepAlive(...),
 * that result in the process loop returning an error.
 */
void test_MQTT_ProcessLoop_handleKeepAlive_Error_Paths4( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };
    uint32_t packetSize = MQTT_PACKET_PINGREQ_SIZE;

    setupTransportInterface( &transport );
    transport.recv = transportRecvNoData;

    setupNetworkBuffer( &networkBuffer );

    modifyIncomingPacketStatus = MQTTNoDataAvailable;
    globalEntryTime = MQTT_PINGRESP_TIMEOUT_MS + 1;

    /* Coverage for the branch path where PINGRESP timeout interval has expired. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    globalEntryTime = PACKET_RX_TIMEOUT_MS + 1;
    context.keepAliveIntervalSec = ( PACKET_TX_TIMEOUT_MS / 1000 ) + 1U;
    context.lastPacketTxTime = 0;
    context.lastPacketRxTime = 0;
    context.pingReqSendTimeMs = 0;
    context.waitingForPingResp = false;

    /* Set the index to non-zero value to show that there is some data in the buffer
     * to be processed. */
    context.index = 12;

    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );

    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    currentPacketType = MQTT_PACKET_TYPE_PINGRESP;
    incomingPacket.type = currentPacketType;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTNeedMoreBytes );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_SerializePingreq_ExpectAnyArgsAndReturn( MQTTSuccess );

    mqttStatus = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL( MQTTNeedMoreBytes, mqttStatus );
}

/**
 * @brief This test case covers all calls to the private method,
 * handleKeepAlive(...),
 * that result in the process loop returning an error.
 */
void test_MQTT_ProcessLoop_handleKeepAlive_Error_Paths5( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    setupTransportInterface( &transport );
    transport.recv = transportRecvNoData;

    setupNetworkBuffer( &networkBuffer );

    modifyIncomingPacketStatus = MQTTNoDataAvailable;
    globalEntryTime = MQTT_PINGRESP_TIMEOUT_MS + 1;

    /* Coverage for the branch path where PINGRESP timeout interval has expired. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    globalEntryTime = PACKET_RX_TIMEOUT_MS - 1U;
    context.keepAliveIntervalSec = ( PACKET_TX_TIMEOUT_MS / 1000 ) + 1U;
    context.lastPacketTxTime = 0;
    context.lastPacketRxTime = 0;
    context.pingReqSendTimeMs = 0;
    context.waitingForPingResp = false;

    /* Set the index to non-zero value to show that there is some data in the buffer
     * to be processed. */
    context.index = 12;

    /* Set expected return values in the loop. */
    resetProcessLoopParams( &expectParams );

    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    currentPacketType = MQTT_PACKET_TYPE_PINGRESP;
    incomingPacket.type = currentPacketType;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTNeedMoreBytes );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );

    mqttStatus = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL( MQTTNeedMoreBytes, mqttStatus );
}

/**
 * @brief This test mocks a failing transport receive and runs multiple
 * iterations of the process loop, resulting in returning MQTTRecvFailed.
 */
void test_MQTT_ProcessLoop_Receive_Failed( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };

    setupNetworkBuffer( &networkBuffer );
    setupTransportInterface( &transport );
    transport.writev = transportWritevFail;

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport,
                            getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBCOMP;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTRecvFailed );

    mqttStatus = MQTT_ProcessLoop( &context );

    TEST_ASSERT_EQUAL( MQTTRecvFailed, mqttStatus );
}

/**
 * @brief Set the initial entry time close to the maximum value, causing
 * an overflow. This test then checks that the process loop still runs for the
 * expected number of iterations in spite of this.
 */
void test_MQTT_ProcessLoop_Timer_Overflow( void )
{
    MQTTStatus_t mqttStatus = { 0 };
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPublishState_t publishState = MQTTPubAckSend;
    MQTTPublishState_t ackState = MQTTPublishDone;
    MQTTPubAckInfo_t incomingPublishRecords[ 10 ];
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTTPublishInfo_t publishInfo = { 0 };

    publishInfo.qos = MQTTQoS1;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    incomingPacket.type = MQTT_PACKET_TYPE_PUBLISH;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;

    globalEntryTime = UINT32_MAX - MQTT_OVERFLOW_OFFSET;

    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );

    mqttStatus = MQTT_InitStatefulQoS( &context, NULL, 0, incomingPublishRecords, 10, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    /* Assume QoS = 1 so that a PUBACK will be sent after receiving PUBLISH. */
    MQTT_DeserializePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializePublish_ReturnThruPtr_pPublishInfo( &publishInfo );
    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStatePublish_ReturnThruPtr_pNewState( &publishState );
    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &ackState );

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    /* Assume QoS = 1 so that a PUBACK will be sent after receiving PUBLISH. */
    MQTT_DeserializePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializePublish_ReturnThruPtr_pPublishInfo( &publishInfo );
    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStatePublish_ReturnThruPtr_pNewState( &publishState );
    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &ackState );

    mqttStatus = MQTT_ProcessLoop( &context );

    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

/* ========================================================================== */

/**
 * @brief Test that MQTT_ReceiveLoop() works as intended. Since the only difference
 * between this and the process loop is keep alive, we only need to test the
 * differences for coverage.
 */
void test_MQTT_ReceiveLoop( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context,
                                       &outgoingRecords, 4,
                                       &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    /* Verify that a NULL Context returns an error. */
    mqttStatus = MQTT_ReceiveLoop( NULL );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    /* Verify that a NULL time function returns an error. */
    context.getTime = NULL;
    mqttStatus = MQTT_ReceiveLoop( &context );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
    context.getTime = getTime;

    /* Verify that a null fixed network buffer returns an error. */
    context.networkBuffer.pBuffer = NULL;
    mqttStatus = MQTT_ReceiveLoop( &context );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
    setupNetworkBuffer( &( context.networkBuffer ) );

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTBadResponse );
    /* Error case, for branch coverage. */
    mqttStatus = MQTT_ReceiveLoop( &context );
    TEST_ASSERT_EQUAL( MQTTBadResponse, mqttStatus );

    /* This will cover the case when there is data available in the buffer to be processed but
     * no additional bytes have been received by the transport interface. */
    context.transportInterface.recv = transportRecvNoData;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTBadResponse );
    /* Error case, for branch coverage. */
    mqttStatus = MQTT_ReceiveLoop( &context );
    TEST_ASSERT_EQUAL( MQTTBadResponse, mqttStatus );

    /* Reset the index to clear the buffer of any remaining data. */
    context.index = 0;
    /* Keep Alive should not trigger.*/
    context.keepAliveIntervalSec = 1;
    mqttStatus = MQTT_ReceiveLoop( &context );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    TEST_ASSERT_FALSE( context.controlPacketSent );

    /* Test with a dummy getTime to ensure there's no infinite loops. */
    context.getTime = getTimeDummy;
    mqttStatus = MQTT_ReceiveLoop( &context );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    context.getTime = getTime;

    /* Receive a PINGRESP. */
    mqttStatus = MQTT_ReceiveLoop( &context );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

void test_MQTT_ProcessLoop_handleIncomingAck_Error_Paths1( void )
{
    MQTTStatus_t status;
    MQTTPublishState_t stateAfterDeserialize;
    MQTTPublishState_t stateAfterSerialize;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    /*Update state returns bad response.*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTT_InitConnect_Stub( initConnectProperties_cb );
    status = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );

    context.connectStatus = MQTTConnected;

    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubRelSend;
    stateAfterSerialize = MQTTPubCompPending;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterDeserialize );
    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTBadResponse );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterSerialize );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTBadResponse, status );

    /*Packet size is greater than the allowed maximum packet size.*/

    context.connectionProperties.serverMaxPacketSize = 1;
    context.connectStatus = MQTTConnected;
    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubRelSend;
    stateAfterSerialize = MQTTPubCompPending;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterDeserialize );
    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

void test_MQTT_ProcessLoop_handleIncomingAck_Error_Paths2( void )
{
    MQTTStatus_t status;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };

    /*Update state returns bad response.*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    context.connectStatus = MQTTConnected;
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    modifyIncomingPacketStatus = MQTTSuccess;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTBadParameter );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

void test_MQTT_ProcessLoop_handleIncomingAck_Error_Paths3( void )
{
    MQTTStatus_t status;
    MQTTPublishState_t stateAfterDeserialize;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint16_t packetId = 2;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };

    /*Invalid packet parameters.*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback2, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );

    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    context.connectStatus = MQTTConnected;
    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubRelSend;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeAck_ReturnThruPtr_pPacketId( &packetId );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterDeserialize );
    MQTT_ValidatePublishAckProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetAckPacketSize_ExpectAnyArgsAndReturn( MQTTBadParameter );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

void test_MQTT_ProcessLoop_handleIncomingAck_Error_Paths4( void )
{
    MQTTStatus_t status;
    MQTTPublishState_t stateAfterDeserialize;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint16_t packetId = 2;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };

    /*Invalid packet parameters.*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback2, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    context.connectStatus = MQTTConnected;
    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubRelSend;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeAck_ReturnThruPtr_pPacketId( &packetId );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterDeserialize );
    MQTT_ValidatePublishAckProperties_ExpectAnyArgsAndReturn( MQTTBadParameter );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

void test_MQTT_ProcessLoop_handleIncomingAck_Error_Paths_disconnect( void )
{
    MQTTStatus_t status;
    MQTTPublishState_t stateAfterDeserialize;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint16_t packetId = 1;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTTPublishInfo_t publishInfo = { 0 };

    publishInfo.qos = MQTTQoS1;

    memset( &globalMQTTContext, 0, sizeof( globalMQTTContext ) );

    /*Using event call back to set reason string and user properties,*/
    setupTransportInterface( &transport );
    transport.send = transportSendFailure;
    setupNetworkBuffer( &networkBuffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBLISH;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &globalMQTTContext, &transport, getTime, eventCallbackNopropsNoReason, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    globalMQTTContext.connectStatus = MQTTConnected;
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    globalMQTTContext.ackPropsBuffer = ackPropsBuffer;

    globalMQTTContext.connectionProperties.serverMaxPacketSize = MQTT_MAX_PACKET_SIZE;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_InitStatefulQoS( &globalMQTTContext,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubRecSend;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializePublish_ReturnThruPtr_pPacketId( &packetId );
    MQTT_DeserializePublish_ReturnThruPtr_pPublishInfo( &publishInfo );
    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStatePublish_ReturnThruPtr_pNewState( &stateAfterDeserialize );

    MQTT_SerializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );

    status = MQTT_ProcessLoop( &globalMQTTContext );
    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}

void test_MQTT_ProcessLoop_handleIncomingAck_Happy_Paths2( void )
{
    MQTTStatus_t status;
    MQTTPublishState_t stateAfterDeserialize;
    MQTTPublishState_t stateAfterSerialize;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint16_t packetId = 1;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    /*Using event call back to set reason string and user properties,*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback2, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    context.connectStatus = MQTTConnected;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );

    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;

    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubRelSend;
    stateAfterSerialize = MQTTPubCompPending;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeAck_ReturnThruPtr_pPacketId( &packetId );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterDeserialize );
    MQTT_ValidatePublishAckProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetAckPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeAckFixed_Stub( MQTTV5_SerializeAckFixed_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterSerialize );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

void test_MQTT_ProcessLoop_handleIncomingPublish_Happy_Paths3( void )
{
    MQTTStatus_t status;
    MQTTPublishState_t stateAfterDeserialize;
    MQTTPublishState_t stateAfterSerialize;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint16_t packetId = 1;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTTPublishInfo_t publishInfo = { 0 };

    publishInfo.qos = MQTTQoS1;

    /*Using event call back to set reason string and user properties,*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBLISH;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback3, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    context.connectStatus = MQTTConnected;
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubRecSend;
    stateAfterSerialize = MQTTPubRelPending;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializePublish_ReturnThruPtr_pPacketId( &packetId );
    MQTT_DeserializePublish_ReturnThruPtr_pPublishInfo( &publishInfo );
    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStatePublish_ReturnThruPtr_pNewState( &stateAfterDeserialize );
    MQTT_GetAckPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeAckFixed_Stub( MQTTV5_SerializeAckFixed_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterSerialize );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

void test_MQTT_ProcessLoop_handleIncomingPublish_Happy_Paths4( void )
{
    MQTTStatus_t status;
    MQTTPublishState_t stateAfterDeserialize;
    MQTTPublishState_t stateAfterSerialize;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint16_t packetId = 1;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTTPublishInfo_t publishInfo = { 0 };

    publishInfo.qos = MQTTQoS1;

    /*Using event call back to set reason string and user properties,*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBLISH;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback3, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    context.connectStatus = MQTTConnected;
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubAckSend;
    stateAfterSerialize = MQTTPublishDone;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializePublish_ReturnThruPtr_pPacketId( &packetId );
    MQTT_DeserializePublish_ReturnThruPtr_pPublishInfo( &publishInfo );
    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStatePublish_ReturnThruPtr_pNewState( &stateAfterDeserialize );
    MQTT_GetAckPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeAckFixed_Stub( MQTTV5_SerializeAckFixed_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterSerialize );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

void test_MQTT_ProcessLoop_handleIncomingAck_Happy_Paths3( void )
{
    MQTTStatus_t status;
    MQTTPublishState_t stateAfterDeserialize;
    MQTTPublishState_t stateAfterSerialize;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint16_t packetId = 1;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    /*Using event call back to set reason string and user properties,*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback4, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    context.connectStatus = MQTTConnected;
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubRelSend;
    stateAfterSerialize = MQTTPubCompPending;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeAck_ReturnThruPtr_pPacketId( &packetId );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterDeserialize );
    MQTT_GetAckPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeAckFixed_Stub( MQTTV5_SerializeAckFixed_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterSerialize );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

void test_MQTT_ProcessLoop_handleIncomingAck_Error_PathsInvalidRC( void )
{
    MQTTStatus_t status;
    MQTTPublishState_t stateAfterDeserialize;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint16_t packetId = 1;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    /*Using event call back to set reason string and user properties,*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback3, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    context.connectStatus = MQTTConnected;
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubRelSend;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeAck_ReturnThruPtr_pPacketId( &packetId );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterDeserialize );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

void test_MQTT_ProcessLoop_handleIncomingAck_Happy_Paths_Send_Pubcomp( void )
{
    MQTTStatus_t status;
    MQTTPublishState_t stateAfterDeserialize;
    MQTTPublishState_t stateAfterSerialize;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint16_t packetId = 1;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    /*Using event call back to set reason string and user properties,*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREL;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback4, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    context.connectStatus = MQTTConnected;
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubCompSend;
    stateAfterSerialize = MQTTPublishDone;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeAck_ReturnThruPtr_pPacketId( &packetId );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterDeserialize );
    MQTT_GetAckPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeAckFixed_Stub( MQTTV5_SerializeAckFixed_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterSerialize );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

void test_MQTT_ProcessLoop_handleIncomingPublish_Error_Paths_Send_Puback( void )
{
    MQTTStatus_t status;
    MQTTPublishState_t stateAfterDeserialize;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint16_t packetId = 1;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTTPublishInfo_t publishInfo = { 0 };

    publishInfo.qos = MQTTQoS1;

    /*Using event call back to set reason string and user properties,*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBLISH;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback4, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    context.connectStatus = MQTTConnected;
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubAckSend;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializePublish_ReturnThruPtr_pPacketId( &packetId );
    MQTT_DeserializePublish_ReturnThruPtr_pPublishInfo( &publishInfo );
    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStatePublish_ReturnThruPtr_pNewState( &stateAfterDeserialize );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

void test_MQTT_ProcessLoop_handleIncomingAck_Happy_Paths4( void )
{
    MQTTStatus_t status;
    MQTTPublishState_t stateAfterDeserialize;
    MQTTPublishState_t stateAfterSerialize;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint16_t packetId = 1;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    /*Using event call back to set reason string and user properties,*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback4, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    context.connectStatus = MQTTConnected;
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubRelSend;
    stateAfterSerialize = MQTTPubCompPending;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeAck_ReturnThruPtr_pPacketId( &packetId );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterDeserialize );
    MQTT_GetAckPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeAckFixed_Stub( MQTTV5_SerializeAckFixed_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterSerialize );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

void test_MQTT_ProcessLoop_handleIncomingAck_Error_Paths5( void )
{
    MQTTStatus_t status;
    MQTTPublishState_t stateAfterDeserialize;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint16_t packetId = 1;
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    /*Unable to send the packet using transport interface.*/
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback2, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );

    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    context.connectStatus = MQTTConnected;
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    context.transportInterface.send = transportSendNoBytes;
    context.transportInterface.writev = NULL;
    modifyIncomingPacketStatus = MQTTSuccess;
    stateAfterDeserialize = MQTTPubRelSend;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeAck_ReturnThruPtr_pPacketId( &packetId );
    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &stateAfterDeserialize );
    MQTT_ValidatePublishAckProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetAckPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    serializeAckFixed_Stub( MQTTV5_SerializeAckFixed_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}

void test_MQTT_ProcessLoop_handleIncomingDisconnect( void )
{
    MQTTStatus_t status;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTReasonCodeInfo_t disconnectInfo;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };

    memset( &disconnectInfo, 0x0, sizeof( disconnectInfo ) );
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );

    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    incomingPacket.type = MQTT_PACKET_TYPE_DISCONNECT;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeDisconnect_IgnoreAndReturn( MQTTSuccess );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );

    context.connectStatus = MQTTConnected;
    /* Invalid packet parameters. */
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    /* Return bad response. */
    MQTT_DeserializeDisconnect_IgnoreAndReturn( MQTTBadResponse );

    /* In case of malformed packet, the library must ignore the packet and send a disconnect
     * packet of it's own with a reason code of malformed packet. */
    MQTT_GetDisconnectPacketSize_Stub( MQTT_GetDisconnectPacketSize_ExpectReasonMalformed );
    serializeDisconnectFixed_Stub( serializeDisconnectFixed_cb_OneByte );

    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    status = MQTT_ProcessLoop( &context );

    /* On failure to process the disconnect packet, coreMQTT should send a
     * Disconnect of it's own and disconnect. */
    TEST_ASSERT_EQUAL_INT( MQTTStatusNotConnected, status );
}

void test_incoming_disconnect_failsSendingDisconnect( void )
{
    MQTTStatus_t status;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTReasonCodeInfo_t disconnectInfo;
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    memset( &disconnectInfo, 0x0, sizeof( disconnectInfo ) );
    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    incomingPacket.type = MQTT_PACKET_TYPE_DISCONNECT;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );

    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    context.connectStatus = MQTTConnected;

    /* Invalid packet parameters. */
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    /* Return bad response. */
    MQTT_DeserializeDisconnect_IgnoreAndReturn( MQTTBadResponse );

    /* In case of malformed packet, the library must ignore the packet and send a disconnect
     * packet of it's own with a reason code of malformed packet. */
    MQTT_GetDisconnectPacketSize_ExpectAnyArgsAndReturn( MQTTBadResponse );

    status = MQTT_ProcessLoop( &context );

    /* On failure to process the disconnect packet, coreMQTT should send a
     * Disconnect of it's own and disconnect. */
    TEST_ASSERT_EQUAL_INT( MQTTBadResponse, status );
}

static void setupSubscriptionInfo( MQTTSubscribeInfo_t * pSubscribeInfo )
{
    pSubscribeInfo->qos = MQTTQoS1;
    pSubscribeInfo->pTopicFilter = MQTT_SAMPLE_TOPIC_FILTER;
    pSubscribeInfo->topicFilterLength = MQTT_SAMPLE_TOPIC_FILTER_LENGTH;
    pSubscribeInfo->noLocalOption = 0;
    pSubscribeInfo->retainAsPublishedOption = 0;
    pSubscribeInfo->retainHandlingOption = retainSendOnSubIfNotPresent;
}


static uint8_t * MQTTV5_SerializeSubscribedHeader_cb( uint32_t remainingLength,
                                                      uint8_t * pIndex,
                                                      uint16_t packetId,
                                                      int numcallbacks )
{
    ( void ) remainingLength;
    ( void ) pIndex;
    ( void ) packetId;
    ( void ) numcallbacks;

    return pIndex;
}

static uint8_t * MQTT_SerializeSubscribedHeader_cb2( uint32_t remainingLength,
                                                     uint8_t * pIndex,
                                                     uint16_t packetId,
                                                     int numcallbacks )
{
    ( void ) remainingLength;
    ( void ) pIndex;
    ( void ) packetId;
    ( void ) numcallbacks;

    memcpy( pIndex, SubscribeHeader, SubscribeHeaderLength );

    return pIndex + SubscribeHeaderLength;
}

static uint8_t * MQTT_SerializeUnsubscribedHeader_cb2( uint32_t remainingLength,
                                                       uint8_t * pIndex,
                                                       uint16_t packetId,
                                                       int numcallbacks )
{
    ( void ) remainingLength;
    ( void ) pIndex;
    ( void ) packetId;
    ( void ) numcallbacks;

    memcpy( pIndex, UnsubscribeHeader, UnsubscribeHeaderLength );

    return pIndex + UnsubscribeHeaderLength;
}


void test_MQTTV5_Subscribe_invalid_params( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };

    /* Call subscribe with a NULL context. */
    mqttStatus = MQTT_Subscribe( NULL, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );


    /* Call  with a NULL subscription list. */
    mqttStatus = MQTT_Subscribe( &context, NULL, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    /* Call subscribe with 0 subscriptions. */
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 0, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    /* Packet ID cannot be 0 per MQTT 5.0 spec. */
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, 0, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    /* Incoming publish records NULL but QoS > 0. */
    subscribeInfo.qos = MQTTQoS1;
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, 10, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );
    subscribeInfo.qos = MQTTQoS0;

    /* Test topic filter length is zero */
    subscribeInfo.pTopicFilter = "test/topic";
    subscribeInfo.topicFilterLength = 0;
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    /* Test NULL topic filter */
    subscribeInfo.pTopicFilter = NULL;
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    subscribeInfo.topicFilterLength = 2;
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    subscribeInfo.pTopicFilter = "abc/def";
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );

    /* Test invalid QoS level */
    subscribeInfo.qos = 3; /* QoS must be 0, 1, or 2 */
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    /* Test invalid shared subscription */
    subscribeInfo.qos = 0;
    subscribeInfo.pTopicFilter = "$share/invalid#";
    subscribeInfo.noLocalOption = 0;
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    subscribeInfo.pTopicFilter = "$share/abc/#";
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    subscribeInfo.pTopicFilter = "abc";
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );
    subscribeInfo.retainHandlingOption = 3;
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    subscribeInfo.retainHandlingOption = 1;
    subscribeInfo.qos = 3;
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    subscribeInfo.qos = 0;
    subscribeInfo.retainHandlingOption = 0;
    context.connectionProperties.isWildcardAvailable = 0U;
    subscribeInfo.pTopicFilter = "$share/abc/#";
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    subscribeInfo.qos = 0;
    subscribeInfo.retainHandlingOption = 0;
    context.connectionProperties.isWildcardAvailable = 1U;
    subscribeInfo.pTopicFilter = "$share/abc/#";
    context.connectionProperties.isSharedAvailable = 0U;
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    subscribeInfo.pTopicFilter = "$share/+/abc";
    context.connectionProperties.isSharedAvailable = 1U;
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    /* Test shared subscription with '#' in share name */
    subscribeInfo.pTopicFilter = "$share/group#name/topic";
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );
    context.connectionProperties.isSharedAvailable = 1U;
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    /* Test shared subscription with empty share name */
    subscribeInfo.pTopicFilter = "$share//topic";
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    /* Test shared subscription with no topic after share name */
    subscribeInfo.pTopicFilter = "$share/group/";
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    /* Test topic filter with wildcard when wildcards are not supported */
    context.connectionProperties.isWildcardAvailable = 0U;
    subscribeInfo.pTopicFilter = "topic/#";
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    /* Test topic filter with plus wildcard when wildcards are not supported */

    context.connectionProperties.isWildcardAvailable = 0U;
    subscribeInfo.pTopicFilter = "topic/+/abc";
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    subscribeInfo.pTopicFilter = "topic/+/subtopic/#";
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    /* Test shared subscription with invalid characters in share name */
    subscribeInfo.pTopicFilter = "$share/group#/topic";
    subscribeInfo.topicFilterLength = strlen( subscribeInfo.pTopicFilter );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );
}

/**
 * @brief Test that the wildcard check is bounded by topicFilterLength.
 *
 * A topic filter is a pointer paired with a separate topicFilterLength and is
 * not required to be NUL-terminated, so a '#' or '+' byte sitting past
 * topicFilterLength inside a larger caller-owned buffer must not affect the
 * result. Two buffers identical within topicFilterLength and differing only at
 * the byte just past it must therefore produce the same status.
 */
void test_MQTTV5_Subscribe_WildcardCheck_HonorsTopicFilterLength( void )
{
    MQTTStatus_t cleanStatus;
    MQTTStatus_t trappedStatus;
    MQTTContext_t context = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    char cleanBuffer[ 16 ];
    char trappedBuffer[ 16 ];

    memset( cleanBuffer, 'X', sizeof( cleanBuffer ) );
    cleanBuffer[ sizeof( cleanBuffer ) - 1U ] = '\0';
    memcpy( cleanBuffer, "alarm", 5U );

    memcpy( trappedBuffer, cleanBuffer, sizeof( cleanBuffer ) );
    trappedBuffer[ 5 ] = '#';

    /* Broker reported that wildcards are unavailable, which selects the
     * wildcard-check branch. */
    context.connectionProperties.isWildcardAvailable = 0U;
    subscribeInfo.qos = MQTTQoS0;
    subscribeInfo.topicFilterLength = 5U;

    /* Reaching the packet-size step returns a sentinel status, distinguishing
     * it from the MQTTBadParameter the wildcard check would return. Both
     * buffers are expected to reach this step. */
    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTNoMemory );
    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTNoMemory );

    subscribeInfo.pTopicFilter = cleanBuffer;
    cleanStatus = MQTT_Subscribe( &context, &subscribeInfo, 1,
                                  MQTT_FIRST_VALID_PACKET_ID, NULL );

    subscribeInfo.pTopicFilter = trappedBuffer;
    trappedStatus = MQTT_Subscribe( &context, &subscribeInfo, 1,
                                    MQTT_FIRST_VALID_PACKET_ID, NULL );

    TEST_ASSERT_EQUAL_INT( cleanStatus, trappedStatus );
}

void test_MQTTV5_Subscribe_ValidateFailure( void )
{
    MQTTStatus_t mqttStatus;
    MQTTSubscribeInfo_t subscribeInfo;
    MQTTContext_t testContext = { 0 };

    memset( &subscribeInfo, 0, sizeof( subscribeInfo ) );

    /* Force the validation function to return an error */
    validateSubscribeReturn = MQTTBadParameter;

    mqttStatus = MQTT_Subscribe( &testContext, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    /* Restore for later tests */
    validateSubscribeReturn = MQTTSuccess;
}

void test_MQTTV5_Subscribe_happy_path( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };

    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    setupSubscriptionInfo( &subscribeInfo );

    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context,
                                       &outgoingRecords, 4,
                                       &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    context.ackPropsBuffer.pBuffer = ackPropsBuf;
    context.ackPropsBuffer.bufferLength = ackPropsBufLength;
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    context.connectStatus = MQTTConnected;
    MQTTPropBuilder_t propBuilder = { 0 };
    uint8_t buf[ 500 ];
    size_t bufLength = sizeof( buf );
    propBuilder.pBuffer = buf;
    propBuilder.bufferLength = bufLength;

    propBuilder.pBuffer[ 0 ] = 0x0B;
    propBuilder.pBuffer[ 1 ] = 2;
    propBuilder.currentIndex = 2;


    /* Verify MQTTSuccess is returned with the following mocks. */
    MQTT_ValidateSubscribeProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    /* Expect the above calls when running MQTT_Subscribe. */
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, &propBuilder );

    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectionProperties.isWildcardAvailable = 0U;
    MQTT_ValidateSubscribeProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, &propBuilder );

    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    MQTT_ValidateSubscribeProperties_ExpectAnyArgsAndReturn( MQTTBadParameter );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, &propBuilder );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );
}

/**
 * @brief This test case verifies that MQTT_Subscribe does not return success if the connect status
 * is anythin but MQTTConnected.
 */
void test_MQTT_Subscribe_happy_path_not_connected( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    setupSubscriptionInfo( &subscribeInfo );

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context,
                                       &outgoingRecords, 4,
                                       &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    context.ackPropsBuffer.pBuffer = ackPropsBuf;
    context.ackPropsBuffer.bufferLength = ackPropsBufLength;
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    /* Test 1 connect status is MQTTNotConnected */
    context.connectStatus = MQTTNotConnected;
    /* Verify MQTTSuccess is returned with the following mocks. */
    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    /* Expect the above calls when running MQTT_Subscribe. */
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTStatusNotConnected, mqttStatus );

    /* Test 2 connect status is MQTTDisconnectPending*/
    context.connectStatus = MQTTDisconnectPending;
    /* Verify MQTTSuccess is returned with the following mocks. */
    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    /* Expect the above calls when running MQTT_Subscribe. */
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTStatusDisconnectPending, mqttStatus );
}

void test_MQTTV5_Subscribe_happy_path1( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo[ 2 ];
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };

    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context,
                                       &outgoingRecords, 4,
                                       &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    /* Need to set the context prop buffer manually. */
    context.ackPropsBuffer.pBuffer = ackPropsBuf;
    context.ackPropsBuffer.bufferLength = ackPropsBufLength;
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    context.connectStatus = MQTTConnected;

    subscribeInfo[ 0 ].qos = MQTTQoS2;
    subscribeInfo[ 0 ].pTopicFilter = "abc";
    subscribeInfo[ 0 ].topicFilterLength = 3;
    subscribeInfo[ 0 ].noLocalOption = 1;
    subscribeInfo[ 0 ].retainAsPublishedOption = 1;
    subscribeInfo[ 0 ].retainHandlingOption = 0;

    subscribeInfo[ 1 ].qos = MQTTQoS0;
    subscribeInfo[ 1 ].pTopicFilter = "def";
    subscribeInfo[ 1 ].retainHandlingOption = 2;
    subscribeInfo[ 1 ].topicFilterLength = 3;
    subscribeInfo[ 1 ].noLocalOption = 0;
    subscribeInfo[ 1 ].retainAsPublishedOption = 0;

    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    /* Expect the above calls when running MQTT_Subscribe. */
    mqttStatus = MQTT_Subscribe( &context, subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );

    subscribeInfo[ 0 ].qos = MQTTQoS0;
    subscribeInfo[ 0 ].pTopicFilter = "def";
    subscribeInfo[ 0 ].retainHandlingOption = 2;
    subscribeInfo[ 0 ].topicFilterLength = 3;
    subscribeInfo[ 0 ].noLocalOption = 0;
    subscribeInfo[ 0 ].retainAsPublishedOption = 0;

    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );

    mqttStatus = MQTT_Subscribe( &context, subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTSuccess, mqttStatus );

    subscribeInfo[ 0 ].qos = 3;
    subscribeInfo[ 0 ].pTopicFilter = "def";
    subscribeInfo[ 0 ].retainHandlingOption = 2;
    subscribeInfo[ 0 ].topicFilterLength = 3;
    subscribeInfo[ 0 ].noLocalOption = 0;
    subscribeInfo[ 0 ].retainAsPublishedOption = 0;

    mqttStatus = MQTT_Subscribe( &context, subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );

    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );
}

void test_MQTTV5_Subscribe_happy_path2( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    context.connectionProperties.isSharedAvailable = 1;
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context,
                                       &outgoingRecords, 4,
                                       &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    context.connectStatus = MQTTConnected;
    /* Verify MQTTSuccess is returned with the following mocks. */
    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    subscribeInfo.qos = MQTTQoS1;
    subscribeInfo.pTopicFilter = "$share/abc/bcd";
    subscribeInfo.topicFilterLength = 14;
    subscribeInfo.noLocalOption = 0;
    subscribeInfo.retainAsPublishedOption = 1;
    subscribeInfo.retainHandlingOption = 0;

    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, mqttStatus );
}

void test_MQTT_Subscribe_MultipleSubscriptions( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo[ 4 ];
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH + 2;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };

    TEST_ASSERT_EQUAL_MESSAGE( 6U, MQTT_SUB_UNSUB_MAX_VECTORS,
                               "This test is configured to work with MQTT_SUB_UNSUB_MAX_VECTORS defined as 6." );

    setupTransportInterface( &transport );
    transport.writev = transportWritevSubscribeSuccess;

    setupNetworkBuffer( &networkBuffer );

    subscribeInfo[ 0 ].qos = MQTTQoS1;
    subscribeInfo[ 0 ].pTopicFilter = MQTT_SAMPLE_TOPIC_FILTER;
    subscribeInfo[ 0 ].topicFilterLength = MQTT_SAMPLE_TOPIC_FILTER_LENGTH;
    subscribeInfo[ 0 ].noLocalOption = 0;
    subscribeInfo[ 0 ].retainAsPublishedOption = 0;
    subscribeInfo[ 0 ].retainHandlingOption = retainSendOnSub;

    subscribeInfo[ 1 ].qos = MQTTQoS2;
    subscribeInfo[ 1 ].pTopicFilter = MQTT_SAMPLE_TOPIC_FILTER1;
    subscribeInfo[ 1 ].topicFilterLength = MQTT_SAMPLE_TOPIC_FILTER_LENGTH1;
    subscribeInfo[ 1 ].noLocalOption = 0;
    subscribeInfo[ 1 ].retainAsPublishedOption = 0;
    subscribeInfo[ 1 ].retainHandlingOption = retainSendOnSub;

    subscribeInfo[ 2 ].qos = MQTTQoS0;
    subscribeInfo[ 2 ].pTopicFilter = MQTT_SAMPLE_TOPIC_FILTER2;
    subscribeInfo[ 2 ].topicFilterLength = MQTT_SAMPLE_TOPIC_FILTER_LENGTH2;
    subscribeInfo[ 2 ].noLocalOption = 0;
    subscribeInfo[ 2 ].retainAsPublishedOption = 0;
    subscribeInfo[ 2 ].retainHandlingOption = retainSendOnSub;

    subscribeInfo[ 3 ].qos = MQTTQoS1;
    subscribeInfo[ 3 ].pTopicFilter = MQTT_SAMPLE_TOPIC_FILTER3;
    subscribeInfo[ 3 ].topicFilterLength = MQTT_SAMPLE_TOPIC_FILTER_LENGTH3;
    subscribeInfo[ 3 ].noLocalOption = 0;
    subscribeInfo[ 3 ].retainAsPublishedOption = 0;
    subscribeInfo[ 3 ].retainHandlingOption = retainSendOnSub;

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    mqttStatus = MQTT_InitStatefulQoS( &context,
                                       &outgoingRecords, 4,
                                       &incomingRecords, 4, NULL, 0 );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    /* Verify MQTTSuccess is returned with the following mocks. */
    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTT_SerializeSubscribedHeader_cb2 );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    /* Expect the above calls when running MQTT_Subscribe. */
    mqttStatus = MQTT_Subscribe( &context, subscribeInfo, 4, MQTT_FIRST_VALID_PACKET_ID, NULL );

    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

void test_MQTTV5_Subscribe_happy_path3( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };

    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    context.connectionProperties.isSharedAvailable = 1;
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );

    mqttStatus = MQTT_InitStatefulQoS( &context,
                                       &outgoingRecords, 4,
                                       &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    context.connectStatus = MQTTConnected;
    /* Verify MQTTSuccess is returned with the following mocks. */
    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    subscribeInfo.qos = MQTTQoS1;
    subscribeInfo.pTopicFilter = "$share/abc/def";
    subscribeInfo.topicFilterLength = 14;
    subscribeInfo.noLocalOption = 0;
    subscribeInfo.retainAsPublishedOption = 1;
    subscribeInfo.retainHandlingOption = 0;

    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, mqttStatus );
}

/**
 * @brief This test case verifies that MQTT_Subscribe returns MQTTSendFailed
 * if transport interface send returns an error.
 */
void test_MQTT_Subscribe_error_paths1( void )
{
    MQTTStatus_t mqttStatus = { 0 };
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;

    /* Verify that an error is propagated when transport interface returns an error. */
    setupNetworkBuffer( &networkBuffer );
    setupSubscriptionInfo( &subscribeInfo );
    subscribeInfo.qos = MQTTQoS0;
    setupTransportInterface( &transport );
    transport.send = transportSendFailure;
    transport.writev = NULL;

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    /* Verify MQTTSendFailed is propagated when transport interface returns an error. */
    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    /* Expect the above calls when running MQTT_Subscribe. */
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTSendFailed, mqttStatus );
}

/**
 * @brief This test case verifies that MQTT_Unsubscribe returns MQTTSendFailed
 * if transport interface send returns an error.
 */
void test_MQTT_Unsubscribe_error_paths1( void )
{
    MQTTStatus_t mqttStatus = { 0 };
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;

    /* Verify that an error is propagated when transport interface returns an error. */
    setupNetworkBuffer( &networkBuffer );
    setupSubscriptionInfo( &subscribeInfo );
    subscribeInfo.qos = MQTTQoS0;
    setupTransportInterface( &transport );
    transport.send = transportSendFailure;
    transport.writev = NULL;

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    /* Verify MQTTSendFailed is propagated when transport interface returns an error. */
    MQTT_GetUnsubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeUnsubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    /* Expect the above calls when running MQTT_Subscribe. */
    mqttStatus = MQTT_Unsubscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTSendFailed, mqttStatus );
}

/**
 * @brief This test case verifies that MQTT_Subscribe returns MQTTSendFailed
 * if transport interface send fails and timer overflows.
 */
void test_MQTT_Subscribe_error_paths_timerOverflowCheck( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;

    globalEntryTime = UINT32_MAX - 2U;

    /* The timer function can be called a maximum of these many times
     * (which is way less than UINT32_MAX). This ensures that if overflow
     * check is not correct, then the timer mock call will fail and assert. */
    getTimeMockCallLimit = MQTT_SEND_TIMEOUT_MS + 1;

    /* Verify that an error is propagated when transport interface returns an error. */
    setupNetworkBuffer( &networkBuffer );
    setupSubscriptionInfo( &subscribeInfo );
    subscribeInfo.qos = MQTTQoS0;
    setupTransportInterface( &transport );
    transport.writev = NULL;
    /* Case when there is timeout in sending data through transport send. */
    transport.send = transportSendNoBytes; /* Use the mock function that returns zero bytes sent. */

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTimeMock, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTSendFailed, mqttStatus );
    TEST_ASSERT_EQUAL( -1, getTimeMockCallLimit );
}

/**
 * @brief This test case verifies that MQTT_Subscribe returns MQTTSendFailed
 * if transport interface send fails and timer overflows.
 */
void test_MQTT_Subscribe_error_paths_timerOverflowCheck1( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;

    globalEntryTime = UINT32_MAX - MQTT_SEND_TIMEOUT_MS + 1;

    /* The timer function can be called a exactly 2 times. First when setting
     * the initial time, next time when checking for timeout.
     */
    getTimeMockBigTimeStepCallLimit = 2;

    /* Verify that an error is propagated when transport interface returns an error. */
    setupNetworkBuffer( &networkBuffer );
    setupSubscriptionInfo( &subscribeInfo );
    subscribeInfo.qos = MQTTQoS0;
    setupTransportInterface( &transport );
    transport.writev = NULL;
    /* Case when there is timeout in sending data through transport send. */
    transport.send = transportSendNoBytes; /* Use the mock function that returns zero bytes sent. */

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTimeMockBigTimeStep, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTSendFailed, mqttStatus );
    TEST_ASSERT_EQUAL( -1, getTimeMockBigTimeStepCallLimit );
}

/**
 * @brief This test case verifies that MQTT_Subscribe returns MQTTSendFailed
 * if transport interface send returns an error.
 */
void test_MQTT_Subscribe_error_paths2( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;

    /* Verify that an error is propagated when transport interface returns an error. */
    setupNetworkBuffer( &networkBuffer );
    setupSubscriptionInfo( &subscribeInfo );
    subscribeInfo.qos = MQTTQoS0;
    setupTransportInterface( &transport );
    transport.writev = NULL;
    /* Case when there is timeout in sending data through transport send. */
    transport.send = transportSendNoBytes; /* Use the mock function that returns zero bytes sent. */

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTSendFailed, mqttStatus );
}

/**
 * @brief This test case verifies that MQTT_Subscribe returns MQTTSendFailed
 * if transport interface fails to send and the connection status is converted to
 * MQTTDisconnectPending
 */
void test_MQTT_Subscribe_error_paths_with_transport_failure( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;

    /* Verify that an error is propagated when transport interface returns an error. */
    setupNetworkBuffer( &networkBuffer );
    setupSubscriptionInfo( &subscribeInfo );
    subscribeInfo.qos = MQTTQoS0;
    setupTransportInterface( &transport );
    transport.writev = NULL;
    transport.send = transportSendFailure;

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTSendFailed, mqttStatus );
    TEST_ASSERT_EQUAL( MQTTDisconnectPending, context.connectStatus );
}

void test_MQTTV5_shared_subscriptions( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;
    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    context.connectionProperties.isSharedAvailable = 1;
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context,
                                       &outgoingRecords, 4,
                                       &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    context.connectStatus = MQTTConnected;
    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    subscribeInfo.pTopicFilter = "$share/abc/bcd";
    subscribeInfo.topicFilterLength = 14;
    subscribeInfo.noLocalOption = 0;
    subscribeInfo.retainAsPublishedOption = 1;
    subscribeInfo.retainHandlingOption = 0;
    subscribeInfo.qos = MQTTQoS2;

    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, mqttStatus );

    subscribeInfo.qos = MQTTQoS1;
    subscribeInfo.retainHandlingOption = 3;
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );
    subscribeInfo.retainHandlingOption = 0;



    /** Invalid Sharename */
    subscribeInfo.pTopicFilter = "$share/abc";
    subscribeInfo.topicFilterLength = 10;

    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );

    subscribeInfo.pTopicFilter = "$share/abc/bcd";
    subscribeInfo.topicFilterLength = 14;
    subscribeInfo.noLocalOption = 1;
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, mqttStatus );
}

/* Suback - Unsuback Happy path */
void test_MQTT_ProcessLoop_handleIncomingAck_Happy_Paths_suback( void )
{
    MQTTStatus_t status;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    /* Modify incoming packet depending on type to be tested. */
    incomingPacket.type = MQTT_PACKET_TYPE_SUBACK;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );

    status = MQTT_InitStatefulQoS( &context,
                                   &outgoingRecords, 4,
                                   &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    modifyIncomingPacketStatus = MQTTSuccess;
    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_ProcessLoop( &context );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
}

/* ========================================================================== */

/**
 * @brief This test case verifies that MQTT_Unsubscribe returns MQTTBadParameter
 * with an invalid parameter. This test case also gives us coverage over
 * the private method, validateSubscribeUnsubscribeParams(...).
 */
void test_MQTT_Unsubscribe_invalid_params( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };

    /* Call subscribe with a NULL context. */
    mqttStatus = MQTT_Unsubscribe( NULL, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    /* Call subscribe with a NULL subscription list. */
    mqttStatus = MQTT_Unsubscribe( &context, NULL, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    /* Call subscribe with 0 subscriptions. */
    mqttStatus = MQTT_Unsubscribe( &context, &subscribeInfo, 0, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    /* Packet ID cannot be 0 per MQTT 5.0 spec. */
    mqttStatus = MQTT_Unsubscribe( &context, &subscribeInfo, 1, 0, NULL );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}


static uint8_t * MQTTV5_SerializeUnsubscribeHeader_cb( uint32_t remainingLength,
                                                       uint8_t * pIndex,
                                                       uint16_t packetId,
                                                       int numcallbacks )
{
    ( void ) remainingLength;
    ( void ) pIndex;
    ( void ) packetId;
    ( void ) numcallbacks;

    return pIndex;
}

/**
 * @brief This test case verifies that MQTT_Unsubscribe returns successfully
 * when valid parameters are passed and all bytes are sent.
 */
void test_MQTT_Unsubscribe_happy_path( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    setupSubscriptionInfo( &subscribeInfo );
    subscribeInfo.qos = MQTTQoS0;

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;
    /* Verify MQTTSuccess is returned with the following mocks. */
    serializeUnsubscribeHeader_Stub( MQTTV5_SerializeUnsubscribeHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );
    MQTT_ValidateUnsubscribeProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetUnsubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );

    /* Expect the above calls when running MQTT_Unsubscribe. */

    MQTTPropBuilder_t propBuilder = { 0 };
    uint8_t buf[ 500 ];
    size_t bufLength = sizeof( buf );
    propBuilder.pBuffer = buf;
    propBuilder.bufferLength = bufLength;

    propBuilder.currentIndex = 10;
    mqttStatus = MQTT_Unsubscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, &propBuilder );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    propBuilder.pBuffer = NULL;
    MQTT_GetUnsubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    mqttStatus = MQTT_Unsubscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, &propBuilder );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    propBuilder.pBuffer = buf;

    MQTT_GetUnsubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    mqttStatus = MQTT_Unsubscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    /*Simulate Failure of MQTT_ValidateUnsubscribeProperties. */
    MQTT_ValidateUnsubscribeProperties_ExpectAnyArgsAndReturn( MQTTBadParameter );
    mqttStatus = MQTT_Unsubscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, &propBuilder );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}

void test_MQTT_Unsubscribe_MultipleSubscriptions( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo[ 5 ];
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };
    uint8_t buf[ 100 ];

    TEST_ASSERT_EQUAL_MESSAGE( 6U, MQTT_SUB_UNSUB_MAX_VECTORS,
                               "This test is configured to work with MQTT_SUB_UNSUB_MAX_VECTORS defined as 6." );

    setupTransportInterface( &transport );
    transport.writev = transportWritevUnsubscribeSuccess;

    setupNetworkBuffer( &networkBuffer );

    subscribeInfo[ 0 ].qos = MQTTQoS1;
    subscribeInfo[ 0 ].pTopicFilter = MQTT_SAMPLE_TOPIC_FILTER;
    subscribeInfo[ 0 ].topicFilterLength = MQTT_SAMPLE_TOPIC_FILTER_LENGTH;

    subscribeInfo[ 1 ].qos = MQTTQoS2;
    subscribeInfo[ 1 ].pTopicFilter = MQTT_SAMPLE_TOPIC_FILTER1;
    subscribeInfo[ 1 ].topicFilterLength = MQTT_SAMPLE_TOPIC_FILTER_LENGTH1;

    subscribeInfo[ 2 ].qos = MQTTQoS0;
    subscribeInfo[ 2 ].pTopicFilter = MQTT_SAMPLE_TOPIC_FILTER2;
    subscribeInfo[ 2 ].topicFilterLength = MQTT_SAMPLE_TOPIC_FILTER_LENGTH2;

    subscribeInfo[ 3 ].qos = MQTTQoS1;
    subscribeInfo[ 3 ].pTopicFilter = MQTT_SAMPLE_TOPIC_FILTER3;
    subscribeInfo[ 3 ].topicFilterLength = MQTT_SAMPLE_TOPIC_FILTER_LENGTH3;

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    mqttStatus = MQTT_InitStatefulQoS( &context,
                                       &outgoingRecords, 4,
                                       &incomingRecords, 4, buf, 0 );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.connectStatus = MQTTConnected;

    /* Verify MQTTSuccess is returned with the following mocks. */
    MQTT_GetUnsubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeUnsubscribeHeader_Stub( MQTT_SerializeUnsubscribedHeader_cb2 );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    /* Expect the above calls when running MQTT_Subscribe. */
    mqttStatus = MQTT_Unsubscribe( &context, subscribeInfo, 4, MQTT_FIRST_VALID_PACKET_ID, NULL );

    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

void test_MQTT_Unsubscribe_happy_path_withUP( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    setupSubscriptionInfo( &subscribeInfo );
    subscribeInfo.qos = MQTTQoS0;
    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    context.connectStatus = MQTTConnected;
    /* Verify MQTTSuccess is returned with the following mocks. */
    serializeUnsubscribeHeader_Stub( MQTTV5_SerializeUnsubscribeHeader_cb );
    MQTT_GetUnsubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    mqttStatus = MQTT_Unsubscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

void test_MQTTV5_Unsubscribe_happy_path( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };

    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;
    MQTTPubAckInfo_t incomingRecords = { 0 };
    MQTTPubAckInfo_t outgoingRecords = { 0 };

    uint8_t ackPropsBuf[ 500 ];
    size_t ackPropsBufLength = sizeof( ackPropsBuf );

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    setupSubscriptionInfo( &subscribeInfo );

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    context.ackPropsBuffer = ackPropsBuffer;
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_InitStatefulQoS( &context,
                                       &outgoingRecords, 4,
                                       &incomingRecords, 4, ackPropsBuf, ackPropsBufLength );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    context.connectStatus = MQTTConnected;
    /* Verify MQTTSuccess is returned with the following mocks. */
    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    /* Expect the above calls when running MQTT_Subscribe. */
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    /*With NULL buffer of propBuilder. */
    MQTTPropBuilder_t propBuilder;
    propBuilder.pBuffer = NULL;
    MQTT_GetSubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetSubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    mqttStatus = MQTT_Subscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, &propBuilder );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}

/**
 * @brief This test case verifies that MQTT_Unsubscribe does not return success
 * when the connection status is anything but MQTTConnected
 */
void test_MQTT_Unsubscribe_not_connected( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTSubscribeInfo_t subscribeInfo = { 0 };
    uint32_t remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    uint32_t packetSize = MQTT_SAMPLE_REMAINING_LENGTH;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    setupSubscriptionInfo( &subscribeInfo );
    subscribeInfo.qos = MQTTQoS0;

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    /* Test 1 Connection status is MQTTNotConnected*/
    context.connectStatus = MQTTNotConnected;
    /* Verify MQTTSuccess is returned with the following mocks. */
    MQTT_GetUnsubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    /* Expect the above calls when running MQTT_Unsubscribe. */
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    mqttStatus = MQTT_Unsubscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTStatusNotConnected, mqttStatus );

    /* Test 2 Connection status is MQTTDisconnectPending*/
    context.connectStatus = MQTTDisconnectPending;
    /* Verify MQTTSuccess is returned with the following mocks. */
    MQTT_GetUnsubscribePacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetUnsubscribePacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );
    serializeSubscribeHeader_Stub( MQTTV5_SerializeSubscribedHeader_cb );
    /* Expect the above calls when running MQTT_Unsubscribe. */
    mqttStatus = MQTT_Unsubscribe( &context, &subscribeInfo, 1, MQTT_FIRST_VALID_PACKET_ID, NULL );
    TEST_ASSERT_EQUAL( MQTTStatusDisconnectPending, mqttStatus );
}


void test_MQTT_Ping_invalid_params( void )
{
    MQTTStatus_t mqttStatus;

    /* Call ping with a NULL context. */
    mqttStatus = MQTT_Ping( NULL );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}

/**
 * @brief This test case verifies that MQTT_Ping returns successfully
 * when valid parameters are passed and all bytes are sent.
 */
void test_MQTT_Ping_happy_path( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t pingreqSize = MQTT_PACKET_PINGREQ_SIZE;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    context.connectStatus = MQTTConnected;
    /* Verify MQTTSuccess is returned. */
    MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &pingreqSize );
    MQTT_SerializePingreq_ExpectAnyArgsAndReturn( MQTTSuccess );
    /* Expect the above calls when running MQTT_Ping. */
    mqttStatus = MQTT_Ping( &context );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    TEST_ASSERT_EQUAL( context.lastPacketTxTime, context.pingReqSendTimeMs );
    TEST_ASSERT_TRUE( context.waitingForPingResp );
}

/**
 * @brief This test case verifies that MQTT_Ping does not returns success
 * if the connection status is anything but MQTTConnect.
 */
void test_MQTT_Ping_not_connected( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t pingreqSize = MQTT_PACKET_PINGREQ_SIZE;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    /* Test 1 when the connection status is  MQTTNotConnected*/
    context.connectStatus = MQTTNotConnected;
    /* Verify MQTTSuccess is returned. */
    MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &pingreqSize );
    MQTT_SerializePingreq_ExpectAnyArgsAndReturn( MQTTSuccess );
    /* Expect the above calls when running MQTT_Ping. */
    mqttStatus = MQTT_Ping( &context );
    TEST_ASSERT_EQUAL( MQTTStatusNotConnected, mqttStatus );

    /* Test 2 when the connection status is  MQTTDisconnectPending*/
    context.connectStatus = MQTTDisconnectPending;
    /* Verify MQTTSuccess is returned. */
    MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &pingreqSize );
    MQTT_SerializePingreq_ExpectAnyArgsAndReturn( MQTTSuccess );
    /* Expect the above calls when running MQTT_Ping. */
    mqttStatus = MQTT_Ping( &context );
    TEST_ASSERT_EQUAL( MQTTStatusDisconnectPending, mqttStatus );
}


/**
 * @brief This test case verifies that MQTT_Ping returns MQTTSendFailed
 * if transport interface send returns an error.
 */
void test_MQTT_Ping_error_path( void )
{
    MQTTStatus_t mqttStatus;
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t pingreqSize = MQTT_PACKET_PINGREQ_SIZE;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    /* Test a network error is returned from sending the PING packet over the
     * transport send . */
    transport.send = transportSendFailure;
    transport.recv = transportRecvFailure;

    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    context.connectStatus = MQTTConnected;
    /* Verify MQTTSendFailed is propagated when transport interface returns an error. */
    MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &pingreqSize );
    MQTT_SerializePingreq_ExpectAnyArgsAndReturn( MQTTSuccess );
    /* Expect the above calls when running MQTT_Ping. */
    mqttStatus = MQTT_Ping( &context );
    TEST_ASSERT_EQUAL( MQTTSendFailed, mqttStatus );

    /* Case when there is timeout in sending data through transport send. */
    transport.recv = transportRecvSuccess;
    transport.send = transportSendNoBytes; /* Use the mock function that returns zero bytes sent. */
    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    context.connectStatus = MQTTConnected;
    MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &pingreqSize );
    MQTT_SerializePingreq_ExpectAnyArgsAndReturn( MQTTSuccess );
    /* Verify that the API returns failure. */
    mqttStatus = MQTT_Ping( &context );
    TEST_ASSERT_EQUAL( MQTTSendFailed, mqttStatus );


    /* Initialize context. */
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
    /* Verify MQTTBadParameter is propagated when getting PINGREQ packet size fails. */
    MQTT_GetPingreqPacketSize_ExpectAnyArgsAndReturn( MQTTBadParameter );
    MQTT_GetPingreqPacketSize_ReturnThruPtr_pPacketSize( &pingreqSize );
    /* Expect the above calls when running MQTT_Ping. */
    mqttStatus = MQTT_Ping( &context );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}

/**
 * @brief Test MQTT_MatchTopic for invalid input parameters.
 */
void test_MQTT_MatchTopic_InvalidInput( void )
{
    bool matchResult = false;

    /* NULL topic name. */
    TEST_ASSERT_EQUAL( MQTTBadParameter, MQTT_MatchTopic( NULL,
                                                          MQTT_SAMPLE_TOPIC_FILTER_LENGTH,
                                                          MQTT_SAMPLE_TOPIC_FILTER,
                                                          MQTT_SAMPLE_TOPIC_FILTER_LENGTH,
                                                          &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Invalid topic name length. */
    TEST_ASSERT_EQUAL( MQTTBadParameter, MQTT_MatchTopic( MQTT_SAMPLE_TOPIC_FILTER,
                                                          0u,
                                                          MQTT_SAMPLE_TOPIC_FILTER,
                                                          MQTT_SAMPLE_TOPIC_FILTER_LENGTH,
                                                          &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* NULL topic filter. */
    TEST_ASSERT_EQUAL( MQTTBadParameter, MQTT_MatchTopic( MQTT_SAMPLE_TOPIC_FILTER,
                                                          MQTT_SAMPLE_TOPIC_FILTER_LENGTH,
                                                          NULL,
                                                          MQTT_SAMPLE_TOPIC_FILTER_LENGTH,
                                                          &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Invalid topic filter length. */
    TEST_ASSERT_EQUAL( MQTTBadParameter, MQTT_MatchTopic( MQTT_SAMPLE_TOPIC_FILTER,
                                                          MQTT_SAMPLE_TOPIC_FILTER_LENGTH,
                                                          MQTT_SAMPLE_TOPIC_FILTER,
                                                          0u,
                                                          &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Invalid output parameter. */
    TEST_ASSERT_EQUAL( MQTTBadParameter, MQTT_MatchTopic( MQTT_SAMPLE_TOPIC_FILTER,
                                                          MQTT_SAMPLE_TOPIC_FILTER_LENGTH,
                                                          MQTT_SAMPLE_TOPIC_FILTER,
                                                          MQTT_SAMPLE_TOPIC_FILTER_LENGTH,
                                                          NULL ) );
}

/**
 * @brief Verifies that MQTT_MatchTopic is able to determine an exact match between the
 * topic name and topic filter.
 */
void test_MQTT_MatchTopic_ExactMatch( void )
{
    const char * pTopicFilter = NULL;
    const char * pTopicName = NULL;
    bool matchResult = false;

    /* Test for topic filter and topic name having exact match. */
    pTopicName = "/test/match";
    pTopicFilter = "/test/match";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* Test for exact match when topic name and filter start with '$' .*/
    pTopicName = "$///";
    pTopicFilter = "$///";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* Test for no match (with no wildcard in the topic filter). */
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     MQTT_SAMPLE_TOPIC_FILTER,
                                                     MQTT_SAMPLE_TOPIC_FILTER_LENGTH,
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Edge case tests (for branch coverage) to match at end with no wildcards. */
    pTopicName = "/test/match/";
    pTopicFilter = "/test/match/a";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "a";
    pTopicFilter = "a/";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Edge case test (for branch coverage) when topic name has more levels
     * than topic filter. */
    pTopicName = "test/match";
    pTopicFilter = "test";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );
}

/**
 * @brief Verifies that MQTT_MatchTopic meets the MQTT 5.0 specification of all
 * cases of matching topic filters that contain the single-level '+' wildcard.
 */
void test_MQTT_MatchTopic_Wildcard_SingleLevel_Match_Cases( void )
{
    const char * pTopicName = NULL;
    const char * pTopicFilter = NULL;
    bool matchResult = false;

    /* Nominal case of topic filter ending with '+' .*/
    pTopicName = "/test/match/level1";
    pTopicFilter = "/test/match/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* Test for match with a topic name starting with '$' .*/
    pTopicName = "$test/match/level1";
    pTopicFilter = "$test/match/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* Test with '+' as the topic filter. */
    pTopicName = "test";
    pTopicFilter = "+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* Test that '+' in topic filter matches topic name containing consecutive
     * level separators, "//" in the corresponding level. */
    pTopicName = "/test//level1";
    pTopicFilter = "/test/+/level1";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* Test with multiple placements of wildcard in topic filter. */
    pTopicName = "/test/match/level1";
    pTopicFilter = "/+/match/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    pTopicName = "/test/match/level1";
    pTopicFilter = "+/+/+/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    pTopicName = "/test///level1";
    pTopicFilter = "/test/+/+/level1";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* Test that match fails when topic name has more levels than topic filter. */
    pTopicName = "/test/match/level1/level2";
    pTopicFilter = "/test/match/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "/";
    pTopicFilter = "+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Edge case where filter ending with '/+' matches topic ending with '/'. */
    pTopicName = "/test/match/";
    pTopicFilter = "/test/match/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );
}

/**
 * @brief Verifies that MQTT_MatchTopic meets the MQTT 5.0 specification for
 * cases of where topic filter containing '+' wildcard do not match topic name.
 */
void test_MQTT_MatchTopic_Wildcard_SingleLevel_No_Match_Cases( void )
{
    const char * pTopicName = NULL;
    const char * pTopicFilter = NULL;
    bool matchResult = false;

    /* Edge case where filter ending with '/+' should not match a topic ending with
     * at parent level. */
    pTopicName = "/test/match";
    pTopicFilter = "/test/match/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Edge case where topic filter starts with '+' and topic name starts with '$'. */
    pTopicName = "$/test/match";
    pTopicFilter = "+/test/match";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Topic name matches all characters with topic filter, but topic filter is invalid. */
    pTopicName = "test/match/level";
    pTopicFilter = "test/match/level+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Invalid topic filter where non-starting '+' is not placed after '/'.*/
    pTopicName = "test/match/level1";
    pTopicFilter = "test/match/level+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Invalid topic filter where intermediate '+' is not followed by '/'.*/
    pTopicName = "test/match/level";
    pTopicFilter = "test/+?level";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );
}

/**
 * @brief Verifies that MQTT_MatchTopic meets the MQTT 5.0 specification of all
 * cases of matching topic filters that contain the multi-level '#' wildcard.
 */
void test_MQTT_MatchTopic_Wildcard_MultiLevel_Match_Cases( void )
{
    const char * pTopicName = NULL;
    const char * pTopicFilter = NULL;
    bool matchResult = false;

    /* Match topic filter ending with '#' with a single level .*/
    pTopicName = "/test/match/level1";
    pTopicFilter = "/test/match/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* Match topic filter ending with '#' with multiple levels in topic name.*/
    pTopicName = "/test/match/level1/level2/level3";
    pTopicFilter = "/test/match/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    pTopicName = "/test/match/level1/level2/level3";
    pTopicFilter = "/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* Match when topic filter is "#" */
    pTopicName = "test/match/level";
    pTopicFilter = "#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* Test for match with a topic name starting with '$' .*/
    pTopicName = "$test/match/level1";
    pTopicFilter = "$test/match/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* Match '#' with topic name ending at the parent level. */
    pTopicName = "/test/match";
    pTopicFilter = "/test/match/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* Edge case where filter ending with '/#' matches topic ending with '/'. */
    pTopicName = "/test/match/";
    pTopicFilter = "/test/match/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* Test for topic filters containing both '+' and '#' wildcard characters. */
    pTopicName = "/test/match";
    pTopicFilter = "+/test/match/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    pTopicName = "/test/match/level";
    pTopicFilter = "+/+/+/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );
}

/**
 * @brief Verifies that MQTT_MatchTopic meets the MQTT 5.0 specification for
 * cases of where topic filter containing '#' wildcard do not match topic name.
 */
void test_MQTT_MatchTopic_Wildcard_MultiLevel_No_Match_Cases( void )
{
    const char * pTopicName = NULL;
    const char * pTopicFilter = NULL;
    bool matchResult = false;

    /* Edge case where topic filter starts with '#' and topic name starts with '$'. */
    pTopicName = "$/test/match";
    pTopicFilter = "#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Invalid topic filter where non-starting '#' is not placed after '/'.*/
    pTopicName = "test/match/level1";
    pTopicFilter = "test/match/level#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Topic name matches all characters with topic filter, but topic filter is invalid. */
    pTopicName = "test/match/level";
    pTopicFilter = "test/match/level?#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "test/match/level";
    pTopicFilter = "test/match/level#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Invalid topic filters that contain '#' at a non-ending position .*/
    pTopicName = "test/match/level1/level2";
    pTopicFilter = "test/match/#/level2";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "test/match/level2";
    pTopicFilter = "#/match/level2";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );
}

/**
 * @brief Verifies that MQTT_MatchTopic matches topic filters that continue past
 * the end of the topic name, as MQTT 5.0 section 4.7.1 requires.
 */
void test_MQTT_MatchTopic_Wildcard_TopicNameEnd_Match_Cases( void )
{
    const char * pTopicName = NULL;
    const char * pTopicFilter = NULL;
    bool matchResult = false;

    /* '#' also matches the parent level. */
    pTopicName = "sport/tennis";
    pTopicFilter = "sport/+/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    pTopicName = "a";
    pTopicFilter = "+/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    /* '+' and '#' match an empty last level. */
    pTopicName = "sport/";
    pTopicFilter = "+/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    pTopicName = "/";
    pTopicFilter = "+/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    pTopicName = "sport/tennis/";
    pTopicFilter = "sport/+/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    pTopicName = "sport/";
    pTopicFilter = "+/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    pTopicName = "sport/";
    pTopicFilter = "sport/+/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    pTopicName = "/";
    pTopicFilter = "/+/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );

    pTopicName = "sport/";
    pTopicFilter = "+/";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( true, matchResult );
}

/**
 * @brief Verifies that MQTT_MatchTopic does not match topic filters that
 * continue past the end of the topic name in any other way.
 */
void test_MQTT_MatchTopic_Wildcard_TopicNameEnd_No_Match_Cases( void )
{
    const char * pTopicName = NULL;
    const char * pTopicFilter = NULL;
    bool matchResult = false;

    /* Levels left in the topic filter that the topic name does not have. */
    pTopicName = "sport";
    pTopicFilter = "sport/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "sport";
    pTopicFilter = "/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "sport/tennis";
    pTopicFilter = "sport/+/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "sport";
    pTopicFilter = "+/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "sport/";
    pTopicFilter = "sport/+/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "/";
    pTopicFilter = "+/+/+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "sport/tennis";
    pTopicFilter = "sport/+/+/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    /* Invalid topic filters. */
    pTopicName = "sport/";
    pTopicFilter = "+/#/";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "a";
    pTopicFilter = "a+";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "a";
    pTopicFilter = "a+/#";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "a";
    pTopicFilter = "a/#/";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );

    pTopicName = "/";
    pTopicFilter = "/+/#/";
    TEST_ASSERT_EQUAL( MQTTSuccess, MQTT_MatchTopic( pTopicName,
                                                     strlen( pTopicName ),
                                                     pTopicFilter,
                                                     strlen( pTopicFilter ),
                                                     &matchResult ) );
    TEST_ASSERT_EQUAL( false, matchResult );
}

void test_MQTT_MatchTopic_topicNameLength_Overflow( void )
{
    const char * pTopicName = "topic";
    size_t topicNameLength = 65536;
    const char * pTopicFilter = "#/match/level2";
    size_t topicFilterlen = 14;
    bool matchResult = false;

    /* Topic name length more than maximum allowed length. */
    TEST_ASSERT_EQUAL( MQTTBadParameter, MQTT_MatchTopic( pTopicName,
                                                          topicNameLength,
                                                          pTopicFilter,
                                                          topicFilterlen,
                                                          &matchResult ) );
}

void test_MQTT_MatchTopic_topicFilterLength_Overflow( void )
{
    const char * pTopicName = "topic";
    size_t topicNameLength = 5;
    const char * pTopicFilter = "#/match/level2";
    size_t topicFilterlen = 65536;
    bool matchResult = false;

    /* Topic filter length more than maximum allowed length. */
    TEST_ASSERT_EQUAL( MQTTBadParameter, MQTT_MatchTopic( pTopicName,
                                                          topicNameLength,
                                                          pTopicFilter,
                                                          topicFilterlen,
                                                          &matchResult ) );
}

/**
 * @brief Tests that MQTT_GetSubAckStatusCodes works as expected in parsing the
 * payload information of a SUBACK packet.
 */
void test_MQTT_GetSubAckStatusCodes( void )
{
    MQTTPacketInfo_t mqttPacketInfo = { 0 };
    size_t payloadSize;
    uint8_t * pPayloadStart;
    MQTTStatus_t status = MQTTSuccess;
    uint8_t buffer[ 10 ] = { 0 };

    buffer[ 0 ] = 0;
    buffer[ 1 ] = 1;
    buffer[ 2 ] = 0; /*Length of the properties is 0. */
    buffer[ 3 ] = 0x00;
    buffer[ 4 ] = 0x01;
    buffer[ 5 ] = 0x02;
    buffer[ 6 ] = 0x80;

    /* Process a valid SUBACK packet containing whole range of server response codes. */
    mqttPacketInfo.type = MQTT_PACKET_TYPE_SUBACK;
    mqttPacketInfo.pRemainingData = buffer;

    mqttPacketInfo.remainingLength = MQTT_REMAINING_LENGTH_INVALID;
    status = MQTT_GetSubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    mqttPacketInfo.remainingLength = 7;

    /* decodeSubackProperties fails. */
    decodeSubackPropertyLength_ExpectAnyArgsAndReturn( MQTTBadParameter );
    status = MQTT_GetSubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    /* decodeSubackProperties succeeds. */
    decodeSubackPropertyLength_Stub( decodeSubackPropertyLength_cb );
    status = MQTT_GetSubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_PTR( &buffer[ 3 ], pPayloadStart );
    TEST_ASSERT_EQUAL_INT( MQTTSubAckSuccessQos0, pPayloadStart[ 0 ] );
    TEST_ASSERT_EQUAL_INT( MQTTSubAckSuccessQos1, pPayloadStart[ 1 ] );
    TEST_ASSERT_EQUAL_INT( MQTTSubAckSuccessQos2, pPayloadStart[ 2 ] );
    TEST_ASSERT_EQUAL_INT( MQTTSubAckFailure, pPayloadStart[ 3 ] );
    TEST_ASSERT_EQUAL_INT( 4, payloadSize );

    /* Packet is NULL. */
    status = MQTT_GetSubAckStatusCodes( NULL, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    /* Output parameter, pPayloadStart, is NULL. */
    status = MQTT_GetSubAckStatusCodes( &mqttPacketInfo, NULL, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    /* Output parameter, pPayloadSize, is NULL. */
    status = MQTT_GetSubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    /* Remaining Data is NULL. */
    mqttPacketInfo.pRemainingData = NULL;
    status = MQTT_GetSubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    /* non-SUBACK packet type. */
    mqttPacketInfo.type = MQTT_PACKET_TYPE_CONNACK;
    mqttPacketInfo.pRemainingData = buffer;
    status = MQTT_GetSubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    /* Invalid remaining length value in packet. */
    mqttPacketInfo.remainingLength = 0;
    mqttPacketInfo.type = MQTT_PACKET_TYPE_SUBACK;
    status = MQTT_GetSubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief Helper to initialize a valid UNSUBACK packet with a mix of reason codes.
 */
static void setupUnsubAckPacket( MQTTPacketInfo_t * pPacketInfo,
                                 uint8_t * pBuffer,
                                 size_t bufferSize )
{
    /* buffer layout: [packet id (2)] [prop length (1)] [reason codes...] */
    memset( pBuffer, 0, bufferSize );
    pBuffer[ 0 ] = 0;
    pBuffer[ 1 ] = 1;
    pBuffer[ 2 ] = 0;    /* Length of the properties is 0. */
    pBuffer[ 3 ] = 0x00; /* Reason code: Success. */
    pBuffer[ 4 ] = 0x11; /* Reason code: No subscription existed. */
    pBuffer[ 5 ] = 0x87; /* Reason code: Not authorized. */
    pBuffer[ 6 ] = 0x91; /* Reason code: Packet identifier in use. */

    memset( pPacketInfo, 0, sizeof( *pPacketInfo ) );
    pPacketInfo->type = MQTT_PACKET_TYPE_UNSUBACK;
    pPacketInfo->pRemainingData = pBuffer;
    pPacketInfo->remainingLength = 7;
}

/**
 * @brief MQTT_GetSubAckStatusCodes rejects a SUBACK whose remaining length is
 * consumed entirely by the packet id and properties, leaving zero reason codes
 * (a malformed SUBACK per MQTT 5).
 */
void test_MQTT_GetSubAckStatusCodes_ZeroReasonCodes( void )
{
    MQTTPacketInfo_t mqttPacketInfo = { 0 };
    uint8_t buffer[ 10 ] = { 0 }; /* Contents are irrelevant; decodeSubackPropertyLength is mocked. */
    size_t payloadSize = 99;
    uint8_t * pPayloadStart = NULL;
    MQTTStatus_t status;
    uint32_t propertyLength = 2U; /* properties consume all bytes after the packet id */

    mqttPacketInfo.type = MQTT_PACKET_TYPE_SUBACK;
    mqttPacketInfo.pRemainingData = buffer;
    mqttPacketInfo.remainingLength = 4U; /* packet id (2) + properties (2), no reason codes */

    decodeSubackPropertyLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    decodeSubackPropertyLength_ReturnThruPtr_subackPropertyLength( &propertyLength );

    status = MQTT_GetSubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadResponse, status );
}

/**
 * @brief MQTT_GetUnsubAckStatusCodes rejects an UNSUBACK whose remaining length
 * is consumed entirely by the packet id and properties, leaving zero reason
 * codes (a malformed UNSUBACK per MQTT 5).
 */
void test_MQTT_GetUnsubAckStatusCodes_ZeroReasonCodes( void )
{
    MQTTPacketInfo_t mqttPacketInfo;
    uint8_t buffer[ 10 ]; /* Contents are irrelevant; decodeSubackPropertyLength is mocked. */
    size_t payloadSize = 99;
    uint8_t * pPayloadStart = NULL;
    MQTTStatus_t status;
    uint32_t propertyLength = 2U;

    setupUnsubAckPacket( &mqttPacketInfo, buffer, sizeof( buffer ) );
    mqttPacketInfo.remainingLength = 4U; /* packet id (2) + properties (2), no reason codes */

    decodeSubackPropertyLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    decodeSubackPropertyLength_ReturnThruPtr_subackPropertyLength( &propertyLength );

    status = MQTT_GetUnsubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadResponse, status );
}

/**
 * @brief Tests that MQTT_GetUnsubAckStatusCodes succeeds for a valid UNSUBACK
 * packet and correctly populates the payload pointer and size.
 */
void test_MQTT_GetUnsubAckStatusCodes_Success( void )
{
    MQTTPacketInfo_t mqttPacketInfo;
    uint8_t buffer[ 10 ];
    size_t payloadSize = 0;
    uint8_t * pPayloadStart = NULL;
    MQTTStatus_t status;

    setupUnsubAckPacket( &mqttPacketInfo, buffer, sizeof( buffer ) );

    decodeSubackPropertyLength_Stub( decodeSubackPropertyLength_cb );
    status = MQTT_GetUnsubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );

    TEST_ASSERT_EQUAL_INT( MQTTSuccess, status );
    TEST_ASSERT_EQUAL_PTR( &buffer[ 3 ], pPayloadStart );
    TEST_ASSERT_EQUAL_INT( 0x00, pPayloadStart[ 0 ] );
    TEST_ASSERT_EQUAL_INT( 0x11, pPayloadStart[ 1 ] );
    TEST_ASSERT_EQUAL_INT( 0x87, pPayloadStart[ 2 ] );
    TEST_ASSERT_EQUAL_INT( 0x91, pPayloadStart[ 3 ] );
    TEST_ASSERT_EQUAL_INT( 4, payloadSize );
}

/**
 * @brief MQTT_GetUnsubAckStatusCodes returns MQTTBadParameter when the
 * packet info pointer is NULL.
 */
void test_MQTT_GetUnsubAckStatusCodes_NullPacket( void )
{
    size_t payloadSize;
    uint8_t * pPayloadStart;
    MQTTStatus_t status;

    status = MQTT_GetUnsubAckStatusCodes( NULL, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief MQTT_GetUnsubAckStatusCodes returns MQTTBadParameter when the
 * pPayloadStart output pointer is NULL.
 */
void test_MQTT_GetUnsubAckStatusCodes_NullPayloadStart( void )
{
    MQTTPacketInfo_t mqttPacketInfo;
    uint8_t buffer[ 10 ];
    size_t payloadSize;
    MQTTStatus_t status;

    setupUnsubAckPacket( &mqttPacketInfo, buffer, sizeof( buffer ) );

    status = MQTT_GetUnsubAckStatusCodes( &mqttPacketInfo, NULL, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief MQTT_GetUnsubAckStatusCodes returns MQTTBadParameter when the
 * pPayloadSize output pointer is NULL.
 */
void test_MQTT_GetUnsubAckStatusCodes_NullPayloadSize( void )
{
    MQTTPacketInfo_t mqttPacketInfo;
    uint8_t buffer[ 10 ];
    uint8_t * pPayloadStart;
    MQTTStatus_t status;

    setupUnsubAckPacket( &mqttPacketInfo, buffer, sizeof( buffer ) );

    status = MQTT_GetUnsubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief MQTT_GetUnsubAckStatusCodes returns MQTTBadParameter when the
 * packet type is not UNSUBACK.
 */
void test_MQTT_GetUnsubAckStatusCodes_WrongPacketType( void )
{
    MQTTPacketInfo_t mqttPacketInfo;
    uint8_t buffer[ 10 ];
    size_t payloadSize;
    uint8_t * pPayloadStart;
    MQTTStatus_t status;

    setupUnsubAckPacket( &mqttPacketInfo, buffer, sizeof( buffer ) );
    mqttPacketInfo.type = MQTT_PACKET_TYPE_SUBACK;

    status = MQTT_GetUnsubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief MQTT_GetUnsubAckStatusCodes returns MQTTBadParameter when the
 * remaining data pointer in the packet info is NULL.
 */
void test_MQTT_GetUnsubAckStatusCodes_NullRemainingData( void )
{
    MQTTPacketInfo_t mqttPacketInfo;
    uint8_t buffer[ 10 ];
    size_t payloadSize;
    uint8_t * pPayloadStart;
    MQTTStatus_t status;

    setupUnsubAckPacket( &mqttPacketInfo, buffer, sizeof( buffer ) );
    mqttPacketInfo.pRemainingData = NULL;

    status = MQTT_GetUnsubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief MQTT_GetUnsubAckStatusCodes returns MQTTBadParameter when the
 * remaining length is less than 4 bytes.
 */
void test_MQTT_GetUnsubAckStatusCodes_RemainingLengthTooSmall( void )
{
    MQTTPacketInfo_t mqttPacketInfo;
    uint8_t buffer[ 10 ];
    size_t payloadSize;
    uint8_t * pPayloadStart;
    MQTTStatus_t status;

    setupUnsubAckPacket( &mqttPacketInfo, buffer, sizeof( buffer ) );
    mqttPacketInfo.remainingLength = 3;

    status = MQTT_GetUnsubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief MQTT_GetUnsubAckStatusCodes returns MQTTBadParameter when the
 * remaining length is MQTT_REMAINING_LENGTH_INVALID.
 */
void test_MQTT_GetUnsubAckStatusCodes_RemainingLengthInvalid( void )
{
    MQTTPacketInfo_t mqttPacketInfo;
    uint8_t buffer[ 10 ];
    size_t payloadSize;
    uint8_t * pPayloadStart;
    MQTTStatus_t status;

    setupUnsubAckPacket( &mqttPacketInfo, buffer, sizeof( buffer ) );
    mqttPacketInfo.remainingLength = MQTT_REMAINING_LENGTH_INVALID;

    status = MQTT_GetUnsubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief MQTT_GetUnsubAckStatusCodes propagates the error from
 * decodeSubackPropertyLength when property length decoding fails.
 */
void test_MQTT_GetUnsubAckStatusCodes_DecodePropertyLengthFails( void )
{
    MQTTPacketInfo_t mqttPacketInfo;
    uint8_t buffer[ 10 ];
    size_t payloadSize;
    uint8_t * pPayloadStart;
    MQTTStatus_t status;

    setupUnsubAckPacket( &mqttPacketInfo, buffer, sizeof( buffer ) );

    decodeSubackPropertyLength_ExpectAnyArgsAndReturn( MQTTBadResponse );
    status = MQTT_GetUnsubAckStatusCodes( &mqttPacketInfo, &pPayloadStart, &payloadSize );
    TEST_ASSERT_EQUAL_INT( MQTTBadResponse, status );
}

/**
 * @brief Test MQTT_Status_strerror returns correct strings.
 */
void test_MQTT_Status_strerror( void )
{
    MQTTStatus_t status;
    const char * str = NULL;

    status = MQTTSuccess;
    str = MQTT_Status_strerror( status );
    TEST_ASSERT_EQUAL_STRING( "MQTTSuccess", str );

    status = MQTTBadParameter;
    str = MQTT_Status_strerror( status );
    TEST_ASSERT_EQUAL_STRING( "MQTTBadParameter", str );

    status = MQTTNoMemory;
    str = MQTT_Status_strerror( status );
    TEST_ASSERT_EQUAL_STRING( "MQTTNoMemory", str );

    status = MQTTSendFailed;
    str = MQTT_Status_strerror( status );
    TEST_ASSERT_EQUAL_STRING( "MQTTSendFailed", str );

    status = MQTTRecvFailed;
    str = MQTT_Status_strerror( status );
    TEST_ASSERT_EQUAL_STRING( "MQTTRecvFailed", str );

    status = MQTTBadResponse;
    str = MQTT_Status_strerror( status );
    TEST_ASSERT_EQUAL_STRING( "MQTTBadResponse", str );

    status = MQTTServerRefused;
    str = MQTT_Status_strerror( status );
    TEST_ASSERT_EQUAL_STRING( "MQTTServerRefused", str );

    status = MQTTNoDataAvailable;
    str = MQTT_Status_strerror( status );
    TEST_ASSERT_EQUAL_STRING( "MQTTNoDataAvailable", str );

    status = MQTTIllegalState;
    str = MQTT_Status_strerror( status );
    TEST_ASSERT_EQUAL_STRING( "MQTTIllegalState", str );

    status = MQTTStateCollision;
    str = MQTT_Status_strerror( status );
    TEST_ASSERT_EQUAL_STRING( "MQTTStateCollision", str );

    status = MQTTKeepAliveTimeout;
    str = MQTT_Status_strerror( status );
    TEST_ASSERT_EQUAL_STRING( "MQTTKeepAliveTimeout", str );

    status = MQTTNeedMoreBytes;
    str = MQTT_Status_strerror( status );
    TEST_ASSERT_EQUAL_STRING( "MQTTNeedMoreBytes", str );

    status = MQTTNeedMoreBytes + 1;
    str = MQTT_Status_strerror( status );
    TEST_ASSERT_EQUAL_STRING( "Invalid MQTT Status code", str );
}

/* ========================================================================== */
void test_MQTT_GetPacketId_NULL_Context( void )
{
    uint16_t packetId = 0U;

    packetId = MQTT_GetPacketId( NULL );

    TEST_ASSERT_EQUAL( 0, packetId );
}
/* ========================================================================== */

void test_MQTT_GetPacketId_happy_path( void )
{
    uint16_t packetId = 0U;
    MQTTContext_t mqttContext = { 0 };

    mqttContext.nextPacketId = 5;

    packetId = MQTT_GetPacketId( &mqttContext );

    TEST_ASSERT_EQUAL( 5, packetId );
    TEST_ASSERT_EQUAL( 6, mqttContext.nextPacketId );
}

/* ========================================================================== */
void test_MQTT_GetPacketId_happy_path_uint16_max( void )
{
    uint16_t packetId = 0U;
    MQTTContext_t mqttContext = { 0 };

    mqttContext.nextPacketId = UINT16_MAX;

    packetId = MQTT_GetPacketId( &mqttContext );

    TEST_ASSERT_EQUAL( UINT16_MAX, packetId );
    TEST_ASSERT_EQUAL( 1, mqttContext.nextPacketId );
}
/* ========================================================================== */

void test_MQTT_CancelCallback_null_context( void )
{
    uint16_t packetId = 0U;
    MQTTStatus_t mqttStatus;

    mqttStatus = MQTT_CancelCallback( NULL, packetId );

    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}
/* ========================================================================== */

void test_MQTT_CancelCallback_null_outgoingPublishRecords( void )
{
    uint16_t packetId = 0U;
    MQTTStatus_t mqttStatus;
    MQTTContext_t mqttContext = { 0 };

    mqttContext.outgoingPublishRecords = NULL;

    mqttStatus = MQTT_CancelCallback( &mqttContext, packetId );

    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}
/* ========================================================================== */

void test_MQTT_CancelCallback_happy_path( void )
{
    uint16_t packetId = 0U;
    MQTTStatus_t mqttStatus;
    MQTTContext_t mqttContext = { 0 };

    MQTT_InitConnect_Stub( initConnectProperties_cb );
    mqttContext.outgoingPublishRecords = NULL;
    setUPContext( &mqttContext );

    MQTT_RemoveStateRecord_ExpectAndReturn( &mqttContext, packetId, MQTTSuccess );
    mqttStatus = MQTT_CancelCallback( &mqttContext, packetId );

    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );
}
/* ========================================================================== */

void test_MQTT_InitStatefulQoS_fail_null_context( void )
{
    MQTTStatus_t mqttStatus;
    MQTTPubAckInfo_t pOutgoingPublishRecords[ 10 ] = { 0 };
    MQTTPubAckInfo_t pIncomingPublishRecords[ 10 ] = { 0 };

    mqttStatus = MQTT_InitStatefulQoS( NULL,
                                       pOutgoingPublishRecords,
                                       10,
                                       pIncomingPublishRecords,
                                       10, NULL, 0 );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}
/* ========================================================================== */

void test_MQTT_InitStatefulQoS_zero_outgoing_size( void )
{
    MQTTStatus_t mqttStatus;
    MQTTPubAckInfo_t pOutgoingPublishRecords[ 10 ] = { 0 };
    MQTTPubAckInfo_t pIncomingPublishRecords[ 10 ] = { 0 };

    MQTTContext_t mqttContext = { 0 };

    mqttStatus = MQTT_InitStatefulQoS( &mqttContext,
                                       pOutgoingPublishRecords,
                                       0,
                                       pIncomingPublishRecords,
                                       10, NULL, 0 );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}
/* ========================================================================== */
void test_MQTT_InitStatefulQoS_zero_incoming_size( void )
{
    MQTTStatus_t mqttStatus;
    MQTTPubAckInfo_t pOutgoingPublishRecords[ 10 ] = { 0 };
    MQTTPubAckInfo_t pIncomingPublishRecords[ 10 ] = { 0 };

    MQTTContext_t mqttContext = { 0 };

    mqttStatus = MQTT_InitStatefulQoS( &mqttContext,
                                       pOutgoingPublishRecords,
                                       10,
                                       pIncomingPublishRecords,
                                       0, NULL, 0 );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}
/* ========================================================================== */

void test_MQTT_InitStatefulQoS_callback_is_null( void )
{
    MQTTStatus_t mqttStatus;
    MQTTPubAckInfo_t pOutgoingPublishRecords[ 10 ] = { 0 };
    MQTTPubAckInfo_t pIncomingPublishRecords[ 10 ] = { 0 };

    MQTTContext_t mqttContext = { 0 };

    mqttContext.appCallback = NULL;

    mqttStatus = MQTT_InitStatefulQoS( &mqttContext,
                                       pOutgoingPublishRecords,
                                       10,
                                       pIncomingPublishRecords,
                                       10, NULL, 0 );
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );

    mqttContext.appCallback = eventCallback2;
    mqttStatus = MQTT_InitStatefulQoS( &mqttContext,
                                       pOutgoingPublishRecords, 4,
                                       pIncomingPublishRecords, 4, NULL, 0 );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    uint8_t buffer[ 10 ];
    size_t bufLength = sizeof( buffer );
    MQTTPropertyBuilder_Init_ExpectAnyArgsAndReturn( MQTTBadParameter );
    mqttStatus = MQTT_InitStatefulQoS( &mqttContext,
                                       pOutgoingPublishRecords, 4,
                                       pIncomingPublishRecords, 4, buffer, bufLength );
    /* Need to set the context prop buffer manually. */
    mqttContext.ackPropsBuffer.pBuffer = buffer;
    mqttContext.ackPropsBuffer.bufferLength = bufLength;
    TEST_ASSERT_EQUAL( MQTTBadParameter, mqttStatus );
}
/* ========================================================================== */

MQTTStatus_t decode_utf8_Stub( void )
{
    return MQTTSuccess;
}

void test_validatePublish( void )
{
    MQTTStatus_t status = MQTTSuccess;

    status = MQTT_Publish( NULL, NULL, 2, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    MQTTPublishInfo_t publishInfo = { 0 };
    MQTTContext_t context = { 0 };
    publishInfo.qos = 2;
    status = MQTT_Publish( &context, &publishInfo, 0, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    publishInfo.qos = 0;
    publishInfo.payloadLength = 10;
    publishInfo.pPayload = NULL;
    status = MQTT_Publish( &context, &publishInfo, 10, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );

    publishInfo.pPayload = "abc";
    publishInfo.payloadLength = 3;
    publishInfo.qos = 2;
    status = MQTT_Publish( &context, &publishInfo, 10, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/* ========================================================================== */

void test_MQTT_GetBytesInMQTTVec( void )
{
    TransportOutVector_t pTransportArray[ 10 ] =
    {
        { .iov_base = NULL, .iov_len = 1  },
        { .iov_base = NULL, .iov_len = 2  },
        { .iov_base = NULL, .iov_len = 3  },
        { .iov_base = NULL, .iov_len = 4  },
        { .iov_base = NULL, .iov_len = 5  },
        { .iov_base = NULL, .iov_len = 6  },
        { .iov_base = NULL, .iov_len = 7  },
        { .iov_base = NULL, .iov_len = 8  },
        { .iov_base = NULL, .iov_len = 9  },
        { .iov_base = NULL, .iov_len = 10 },
    };

    MQTTVec_t mqttVec;

    mqttVec.pVector = pTransportArray;
    mqttVec.vectorLen = 10;

    size_t ret;

    MQTTStatus_t status = MQTT_GetBytesInMQTTVec( &mqttVec, &ret );

    TEST_ASSERT_EQUAL( MQTTSuccess, status );
    TEST_ASSERT_EQUAL( 55, ret );
}

void test_MQTT_GetBytesInMQTTVec_AdditionOverflow( void )
{
    TransportOutVector_t pTransportArray[ 3 ] =
    {
        { .iov_base = NULL, .iov_len = SIZE_MAX / 2 },
        { .iov_base = NULL, .iov_len = SIZE_MAX / 2 },
        { .iov_base = NULL, .iov_len = SIZE_MAX / 2 },
    };

    MQTTVec_t mqttVec;

    mqttVec.pVector = pTransportArray;
    mqttVec.vectorLen = 3;

    size_t ret;

    MQTTStatus_t status = MQTT_GetBytesInMQTTVec( &mqttVec, &ret );

    TEST_ASSERT_EQUAL( MQTTBadParameter, status );
}
/* ========================================================================== */

void test_MQTT_SerializeMQTTVec( void )
{
    TransportOutVector_t pTransportArray[ 6 ] =
    {
        { .iov_base = "This ",      .iov_len = strlen( "This " )      },
        { .iov_base = "is ",        .iov_len = strlen( "is " )        },
        { .iov_base = "a ",         .iov_len = strlen( "a " )         },
        { .iov_base = "coreMQTT ",  .iov_len = strlen( "coreMQTT " )  },
        { .iov_base = "unit-test ", .iov_len = strlen( "unit-test " ) },
        { .iov_base = "string.",    .iov_len = strlen( "string." )    }
    };

    uint8_t array[ 50 ] = { 0 };
    MQTTVec_t mqttVec;

    mqttVec.pVector = pTransportArray;
    mqttVec.vectorLen = 6;

    MQTT_SerializeMQTTVec( array, &mqttVec );

    TEST_ASSERT_EQUAL_MEMORY( "This is a coreMQTT unit-test string.", array, strlen( "This is a coreMQTT unit-test string." ) );
    TEST_ASSERT_EQUAL_MEMORY( "\0\0\0\0\0\0\0\0\0\0\0\0\0", &array[ 37 ], 13 );
}

void test_receiveFailed( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    transport.recv = transportRecvFailure;

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );

    mqttContext.connectStatus = MQTTConnected;
    status = MQTT_ProcessLoop( &mqttContext );
    TEST_ASSERT_EQUAL( MQTTRecvFailed, status );
    TEST_ASSERT_EQUAL( MQTTDisconnectPending, mqttContext.connectStatus );
}

/**
 * @brief Tests MQTT_Connect behavior when attempting to resend unacknowledged publishes
 * while the connection status is set to MQTTNotConnected in context->retrieveFunction(...) This is done to cover a branch in sendBuffer(...)
 */
void test_ResendUnackedPublishesWithNotConnected( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresent = true;
    bool sessionPresentResult;
    MQTTStatus_t status = MQTTSuccess;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    uint16_t packetIdentifier = 1;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_Init( &mqttContext, &transport, getTime, eventCallback, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    /**
     * Test : One packet found in ack pending state, Transport Send failed and
     * connectStatus is set to MQTTNotConnected during the retrieveFunction using a stub.
     */

    MQTT_GetConnectPacketSize_IgnoreAndReturn( MQTTSuccess );
    connectInfo.keepAliveSeconds = MQTT_SAMPLE_KEEPALIVE_INTERVAL_S;
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = 2;
    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    sessionPresentResult = false;
    mqttContext.connectStatus = MQTTNotConnected;
    mqttContext.keepAliveIntervalSec = 0;
    mqttContext.transportInterface.send = transportSendFailure;
    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializeConnAck_ReturnThruPtr_pSessionPresent( &sessionPresent );
    MQTT_PubrelToResend_ExpectAnyArgsAndReturn( MQTT_PACKET_TYPE_INVALID );
    MQTT_PublishToResend_ExpectAnyArgsAndReturn( packetIdentifier );

    mqttContext.retrieveFunction = retrieveFunctionNotConnected;

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresentResult, NULL, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTSendFailed, status );
}

void test_MQTT_Connect_MaxPacketSizeBiggerThanBuffer( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    uint32_t timeout = 2;
    bool sessionPresentResult;
    MQTTStatus_t status = MQTTSuccess;
    MQTTPropBuilder_t PropertyBuilder;
    uint32_t receiveMax = UINT32_MAX;

    MQTT_ValidateConnectProperties_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ValidateConnectProperties_ReturnThruPtr_pPacketMaxSizeValue( &receiveMax );

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, timeout, &sessionPresentResult, &PropertyBuilder, NULL );
    TEST_ASSERT_EQUAL_INT( MQTTBadParameter, status );
}

/**
 * @brief Tests MQTT_ProcessLoop behavior when the event callback fails while receiving a PUBREC packet.
 */
void test_eventCallbackFailed( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallbackFail, &networkBuffer );

    mqttContext.connectStatus = MQTTConnected;

    mqttContext.waitingForPingResp = false;
    mqttContext.keepAliveIntervalSec = 0;
    expectParams.incomingPublish = false;
    expectParams.updateStateStatus = MQTTSuccess;
    expectParams.processLoopStatus = MQTTSuccess;
    expectParams.stateAfterDeserialize = MQTTPubRelSend;
    /* Set expected return values in the loop. All success. */
    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    incomingPacket.type = MQTT_PACKET_TYPE_PUBREC;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;


    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );

    MQTT_UpdateStateAck_ExpectAnyArgsAndReturn( expectParams.updateStateStatus );
    MQTT_UpdateStateAck_ReturnThruPtr_pNewState( &expectParams.stateAfterDeserialize );
    status = MQTT_ProcessLoop( &mqttContext );
    TEST_ASSERT_EQUAL( MQTTEventCallbackFailed, status );
}

/**
 * @brief Tests MQTT_ProcessLoop behavior when the event callback fails while receiving a PUBLISH packet.
 */
void test_eventCallbackFailed1( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallbackFail, &networkBuffer );

    mqttContext.connectStatus = MQTTConnected;

    mqttContext.waitingForPingResp = false;
    mqttContext.keepAliveIntervalSec = 0;
    expectParams.incomingPublish = false;
    expectParams.updateStateStatus = MQTTSuccess;
    expectParams.processLoopStatus = MQTTSuccess;
    expectParams.stateAfterDeserialize = MQTTPubAckSend;
    /* Set expected return values in the loop. All success. */
    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    incomingPacket.type = MQTT_PACKET_TYPE_PUBLISH;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;


    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializePublish_ExpectAnyArgsAndReturn( MQTTSuccess );

    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( expectParams.updateStateStatus );
    MQTT_UpdateStatePublish_ReturnThruPtr_pNewState( &expectParams.stateAfterDeserialize );
    status = MQTT_ProcessLoop( &mqttContext );
    TEST_ASSERT_EQUAL( MQTTEventCallbackFailed, status );
}

/**
 * @brief Tests MQTT_ProcessLoop behavior when the event callback returns a buffer which is
 * bigger in size than what is allowed.
 */
void test_eventCallbackFailed_HugeBuffer( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    ProcessLoopReturns_t expectParams = { 0 };
    MQTTPublishInfo_t publishInfo = { 0 };

    publishInfo.qos = MQTTQoS1;
    static MQTTPubAckInfo_t incomingRecords[ 10 ] = { 0 };
    static MQTTPubAckInfo_t outgoingRecords[ 10 ] = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallbackRetHugeBuffer, &networkBuffer );

    MQTTPropBuilder_t ackPropsBuffer;
    setupackPropsBuilder( &ackPropsBuffer );
    status = MQTT_InitStatefulQoS( &mqttContext,
                                   outgoingRecords,
                                   10,
                                   incomingRecords,
                                   10, NULL, 0 );
    mqttContext.ackPropsBuffer = ackPropsBuffer;
    TEST_ASSERT_EQUAL( MQTTSuccess, status );

    mqttContext.connectStatus = MQTTConnected;

    mqttContext.waitingForPingResp = false;
    mqttContext.keepAliveIntervalSec = 0;
    expectParams.incomingPublish = false;
    expectParams.updateStateStatus = MQTTSuccess;
    expectParams.processLoopStatus = MQTTSuccess;
    expectParams.stateAfterDeserialize = MQTTPubAckSend;
    /* Set expected return values in the loop. All success. */
    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    incomingPacket.type = MQTT_PACKET_TYPE_PUBLISH;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;


    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializePublish_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_DeserializePublish_ReturnThruPtr_pPublishInfo( &publishInfo );

    MQTT_UpdateStatePublish_ExpectAnyArgsAndReturn( expectParams.updateStateStatus );
    MQTT_UpdateStatePublish_ReturnThruPtr_pNewState( &expectParams.stateAfterDeserialize );
    status = MQTT_ProcessLoop( &mqttContext );
    TEST_ASSERT_EQUAL( MQTTSendFailed, status );
}

/**
 * @brief Tests MQTT_ProcessLoop behavior when the event callback fails while receiving a SUBACK packet.
 */
void test_eventCallbackFailed2( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallbackFail, &networkBuffer );

    mqttContext.connectStatus = MQTTConnected;

    mqttContext.waitingForPingResp = false;
    mqttContext.keepAliveIntervalSec = 0;
    /* Set expected return values in the loop. All success. */
    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    incomingPacket.type = MQTT_PACKET_TYPE_SUBACK;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );

    status = MQTT_ProcessLoop( &mqttContext );
    TEST_ASSERT_EQUAL( MQTTEventCallbackFailed, status );
}

/**
 * @brief Tests MQTT_ProcessLoop behavior when the event callback fails while receiving a DISCONNECT packet.
 */
void test_eventCallbackFailed3( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallbackFail, &networkBuffer );

    mqttContext.connectStatus = MQTTConnected;

    mqttContext.waitingForPingResp = false;
    mqttContext.keepAliveIntervalSec = 0;
    /* Set expected return values in the loop. All success. */
    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    incomingPacket.type = MQTT_PACKET_TYPE_DISCONNECT;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;


    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeDisconnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    status = MQTT_ProcessLoop( &mqttContext );
    TEST_ASSERT_EQUAL( MQTTEventCallbackFailed, status );
}

/**
 * @brief Tests MQTT_ReceiveLoop behavior when the event callback fails while receiving a PINGRESP packet.
 */
void test_MQTT_ReceiveLoop_KeepAliveCallbackFail( void )
{
    MQTTContext_t context = { 0 };
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    MQTTPacketInfo_t incomingPacket = { 0 };
    MQTTStatus_t mqttStatus;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    mqttStatus = MQTT_Init( &context, &transport, getTime, eventCallbackFail, &networkBuffer );
    TEST_ASSERT_EQUAL( MQTTSuccess, mqttStatus );

    context.networkBuffer.size = MQTT_TEST_BUFFER_LENGTH;

    incomingPacket.type = MQTT_PACKET_TYPE_PINGRESP;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;

    MQTT_ProcessIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_ProcessIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );

    MQTT_DeserializeAck_ExpectAnyArgsAndReturn( MQTTSuccess );

    mqttStatus = MQTT_ReceiveLoop( &context );

    TEST_ASSERT_EQUAL( MQTTEventCallbackFailed, mqttStatus );
}

/**
 * @brief Tests MQTT_Connect behavior when the event callback fails while receiving a CONNACK packet.
 */
void test_eventCallbackFailed4( void )
{
    MQTTContext_t mqttContext = { 0 };
    MQTTConnectInfo_t connectInfo = { 0 };
    MQTTStatus_t status;
    TransportInterface_t transport = { 0 };
    MQTTFixedBuffer_t networkBuffer = { 0 };
    uint32_t packetSize;
    uint32_t remainingLength;

    setupTransportInterface( &transport );
    setupNetworkBuffer( &networkBuffer );

    memset( &mqttContext, 0x0, sizeof( mqttContext ) );
    memset( &connectInfo, 0x00, sizeof( connectInfo ) );
    MQTT_InitConnect_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_Init( &mqttContext, &transport, getTime, eventCallbackFail, &networkBuffer );

    mqttContext.connectStatus = MQTTNotConnected;

    serializeConnectFixedHeader_Stub( serializeConnectFixedHeader_cb );
    MQTTPropAdd_MaxPacketSize_IgnoreAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetConnectPacketSize_IgnoreArg_pPacketSize();
    MQTT_GetConnectPacketSize_IgnoreArg_pRemainingLength();
    MQTT_GetConnectPacketSize_ReturnThruPtr_pPacketSize( &packetSize );
    MQTT_GetConnectPacketSize_ReturnThruPtr_pRemainingLength( &remainingLength );

    encodeVariableLength_Stub( encodeVariableLength_cb_1bytelength );

    mqttContext.waitingForPingResp = false;
    mqttContext.keepAliveIntervalSec = 0;

    /* Set expected return values in the loop. All success. */
    MQTTPacketInfo_t incomingPacket = { 0 };
    /* Modify incoming packet depending on type to be tested. */
    incomingPacket.type = MQTT_PACKET_TYPE_CONNACK;
    incomingPacket.remainingLength = MQTT_SAMPLE_REMAINING_LENGTH;
    incomingPacket.headerLength = MQTT_SAMPLE_REMAINING_LENGTH;


    MQTT_GetIncomingPacketTypeAndLength_ExpectAnyArgsAndReturn( MQTTSuccess );
    MQTT_GetIncomingPacketTypeAndLength_ReturnThruPtr_pIncomingPacket( &incomingPacket );
    MQTT_DeserializeConnAck_ExpectAnyArgsAndReturn( MQTTSuccess );
    bool sessionPresent = false;

    status = MQTT_Connect( &mqttContext, &connectInfo, NULL, 0, &sessionPresent, NULL, NULL );
    TEST_ASSERT_EQUAL( MQTTEventCallbackFailed, status );
}

void test_MQTT_GetPacketTypeString( void )
{
    const char * retval;

    /* Test PUBLISH packet type (special case - checks upper nibble only) */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_PUBLISH );
    TEST_ASSERT_EQUAL_STRING( "PUBLISH", retval );

    /* Test PUBLISH with flags in lower nibble (DUP, QoS, RETAIN) */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_PUBLISH | 0x01 );
    TEST_ASSERT_EQUAL_STRING( "PUBLISH", retval );

    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_PUBLISH | 0x0F );
    TEST_ASSERT_EQUAL_STRING( "PUBLISH", retval );

    /* Test CONNECT packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_CONNECT );
    TEST_ASSERT_EQUAL_STRING( "CONNECT", retval );

    /* Test CONNACK packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_CONNACK );
    TEST_ASSERT_EQUAL_STRING( "CONNACK", retval );

    /* Test PUBACK packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_PUBACK );
    TEST_ASSERT_EQUAL_STRING( "PUBACK", retval );

    /* Test PUBREC packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_PUBREC );
    TEST_ASSERT_EQUAL_STRING( "PUBREC", retval );

    /* Test PUBREL packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_PUBREL );
    TEST_ASSERT_EQUAL_STRING( "PUBREL", retval );

    /* Test PUBCOMP packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_PUBCOMP );
    TEST_ASSERT_EQUAL_STRING( "PUBCOMP", retval );

    /* Test SUBSCRIBE packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_SUBSCRIBE );
    TEST_ASSERT_EQUAL_STRING( "SUBSCRIBE", retval );

    /* Test SUBACK packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_SUBACK );
    TEST_ASSERT_EQUAL_STRING( "SUBACK", retval );

    /* Test UNSUBSCRIBE packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_UNSUBSCRIBE );
    TEST_ASSERT_EQUAL_STRING( "UNSUBSCRIBE", retval );

    /* Test UNSUBACK packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_UNSUBACK );
    TEST_ASSERT_EQUAL_STRING( "UNSUBACK", retval );

    /* Test PINGREQ packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_PINGREQ );
    TEST_ASSERT_EQUAL_STRING( "PINGREQ", retval );

    /* Test PINGRESP packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_PINGRESP );
    TEST_ASSERT_EQUAL_STRING( "PINGRESP", retval );

    /* Test DISCONNECT packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_DISCONNECT );
    TEST_ASSERT_EQUAL_STRING( "DISCONNECT", retval );

    /* Test AUTH packet type */
    retval = MQTT_GetPacketTypeString( MQTT_PACKET_TYPE_AUTH );
    TEST_ASSERT_EQUAL_STRING( "AUTH", retval );

    /* Test unknown/invalid packet type */
    retval = MQTT_GetPacketTypeString( 0x00 );
    TEST_ASSERT_EQUAL_STRING( "UNKNOWN", retval );

    retval = MQTT_GetPacketTypeString( 0xFF );
    TEST_ASSERT_EQUAL_STRING( "UNKNOWN", retval );
}
