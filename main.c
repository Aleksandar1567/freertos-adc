/*
 * @file    main.c
 * @author  Aleksandar Petos (0454/2019)
 * @date    May 2023
 * @brief   Project number 48
 *
 */
/* Standard includes. */
#include <stdio.h>
#include <stdlib.h>

/* FreeRTOS includes. */
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "queue.h"
#include "event_groups.h"

/* Hardware includes. */
#include "msp430.h"

/* User's includes. */
#include "ETF5529_HAL/hal_ETF_5529.h"
/** macro to convert ASCII code to digit */
#define ASCII2DIGIT(x)      (x - '0')
/** macro to convert digit to ASCII code */
#define DIGIT2ASCII(x)      (x + '0')
#define ULONG_MAX                       0xFFFFFFFF
/**
 * @brief Package length
 */
#define PCKG_SIZE    (2)

/** Data counter */
volatile uint8_t data_cnt = 0;
/** Data buffer */
volatile uint8_t data[PCKG_SIZE] = {0};
/** Package received flag, when set the transmit phase begins */
volatile uint8_t package_received = 0;

/* "Task 1" priority. */
#define TASK_1_PRIO           ( 2 )

/* "Task 2" priority. */
#define TASK_2_PRIO           ( 3 )

/* "Task 3" priority. */
#define TASK_3_PRIO            ( 2 )

#define mainADC_CONVERSION_PERIOD    1500

/* Bit masks. */
#define DATA_SENT                   0x02    /* Data is sent. */
//#define BUTTON_S3_PRESSED            0x01
//#define BUTTON_S4_PRESSED            0x04

/* ADC queue. */
#define SEND_TO_QUEUE_FROM_ISR_LENGTH           2
/* Mailbox. */
#define MAILBOX_LENGTH                          1
/* QueueT2 which is used for UART to send max value and
 * xTask3 to send which button is pressed. */
#define QUEUE_T2_LENGTH                         5
typedef struct {
    uint8_t kanal;
    uint16_t vrijednost;
} ADCMessage;

static void prvSetupHardware( void );

/* This queue will be used for sending values from ADC. */
xQueueHandle        xADCQueue;

/* This mailbox will be used for sending average values for channel 0 from xTask1. */
xQueueHandle        xSendMailbox0;

/* This mailbox will be used for sending average values for channel 1 from xTask1. */
xQueueHandle        xSendMailbox1;

/* This queue will be used for receiving which button
 * is pressed and receiving max value from UART. */
xQueueHandle        xQueueT2;

/* This handle will be used as Task 1 instance*/
TaskHandle_t        xTask1Handle;

/* This handle will be used as Task 2 instance*/
TaskHandle_t        xTask2Handle;

/* This handle will be used as Task 3 instance*/
TaskHandle_t        xTask3Handle;

/* Software Timer handler*/
TimerHandle_t       xADCTimer;
/*
 * @brief "ADC timer callback" function
 *
 * It starts conversion every 1500 ms
 */
void    xADCTimerCallback(TimerHandle_t xTimer){
    ADC12CTL0 |= ADC12SC;
}

static void xTask1( void *pvParameters )
{
    /* New received 8bit data */
    uint16_t         primljena_vrijednost[2]      = {0};
    uint8_t     primljeni_kanal[2] = {0};
    uint16_t    srednja_vrijednost[2] ={0};
    ADCMessage primljena_poruka;
    uint16_t    channel_0_buffer[4] = {0};
    uint16_t    channel_1_buffer[4] = {0};
    uint8_t i, k, l;

    for( ; ; )
    {
        i = 0;
        /* Check if new number is received*/
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        while(xQueueReceive(xADCQueue, &primljena_poruka, 0) == pdTRUE){

            primljeni_kanal[i] = primljena_poruka.kanal;
            primljena_vrijednost[i] = primljena_poruka.vrijednost & 0xFFF;
            switch(primljeni_kanal[i]){
            case 0:
                channel_0_buffer[0] = primljena_vrijednost[i];
                for (k = 0; k <3 ; k++){
                    srednja_vrijednost[0] += channel_0_buffer[k];
                }
                srednja_vrijednost[0] = srednja_vrijednost[0] >>2;
                for (k = 3; k > 0; k -- ){
                    channel_0_buffer[k] = channel_0_buffer[k-1];
                }
                break;
            case 1:
                channel_1_buffer[0] = primljena_vrijednost[i];
                for (l = 0; l <3 ; l++){
                    srednja_vrijednost[1] += channel_1_buffer[l];
                }
                srednja_vrijednost[1] = srednja_vrijednost[1] >>2;
                for (l = 3; l > 0; l -- ){
                    channel_1_buffer[l] = channel_1_buffer[l-1];
                }
                break;
            }

            if (i == 0){
                xQueueSendToBack(xSendMailbox0, &srednja_vrijednost[0], portMAX_DELAY);
            }
            else{
                xQueueSendToBack(xSendMailbox1, &srednja_vrijednost[1], portMAX_DELAY);
            }

            i +=1;
        }
    }
}
static void xTask2( void *pvParameters )
{

    uint16_t        primljena_vrijednost = 0;
    uint16_t        primljena_srednja_vrijednost = 0;
    uint16_t        max_value = 0;
    char        string_1[]  = "Diode LD3 ON";
    char        string_2[]  = "Diode LD4 ON";
    char        string_3[]  = "Diode LD3 OFF";
    char        string_4[]  = "Diode LD4 OFF";
    char        *tmp;

    for ( ;; )
    {

        xQueueReceive(xSendMailbox0, &primljena_srednja_vrijednost, portMAX_DELAY);
            /* If primljena_vrijednost from channel 0 is greater than
             * max_value, LED4 ON. */
            if(primljena_srednja_vrijednost > max_value){
                halSET_LED(LED4);
                tmp = string_2;
                while(*tmp != 0){
                    while (!(UCA1IFG&UCTXIFG));
                    UCA1TXBUF   =   *tmp;
                    tmp        +=   1;
                }
            }
            else{
                halCLR_LED(LED4);
                tmp = string_4;
                while(*tmp != 0){
                    while (!(UCA1IFG&UCTXIFG));
                    UCA1TXBUF   =   *tmp;
                    tmp        +=   1;
                }
            }
        xQueueReceive(xSendMailbox1, &primljena_srednja_vrijednost, portMAX_DELAY);
            /* If primljena_vrijednost from channel 1 is greater than
            * max_value, LED3 ON. */
            if(primljena_srednja_vrijednost > max_value){
                halSET_LED(LED3);
                tmp = string_1;
                while(*tmp != 0){
                    while (!(UCA1IFG&UCTXIFG));
                    UCA1TXBUF   =   *tmp;
                    tmp        +=   1;
                }
            }
            else{
                halCLR_LED(LED3);
                tmp = string_3;
                while(*tmp != 0){
                    while (!(UCA1IFG&UCTXIFG));
                    UCA1TXBUF   =   *tmp;
                    tmp        +=   1;
                }
            }

        /* Read number or state of the button from the queue. */
        if(xQueueReceive(xQueueT2, &primljena_vrijednost, 0) == pdTRUE){
            /* Determine what is received. It can be max value from UART or
             * value from xTask3 which gives which button is pressed. */
            switch(primljena_vrijednost){
                case 4097:
                    // button S3 increments
                    /* Increments max_value which is received from UART. */
                    max_value += 1;
                    break;
                case 4098:
                    // button S4 decrements
                    /* Decrements max_value which is received from UART. */
                    max_value -=1;
                    break;
                default:
                    max_value = primljena_vrijednost;
                    break;
            }
        }
    }
}
/*
 * @brief "Task 3" function
 *
 * This task waits for ISR notification on which button is pressed.
 */
static void xTask3( void *pvParameters )
{
    uint16_t i;
    /* Initial button states are 1 because of pull-up configuration. */
    uint8_t         currentButtonState  = 1;
    uint16_t    button;
    for ( ;; )
    {
        /* Wait for notification from ISR*/
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        /* Wait for a little to check that button is still pressed. */
        for(i = 0; i < 1000; i++);
        /* Check if button S3 is pressed. */
        currentButtonState = ((P1IN & 0x10) >> 4);
        if(currentButtonState == 0){
            button = 4097;
            /* Button S3 increments. */
            xQueueSendToBack(xQueueT2, &button, portMAX_DELAY);
            continue;
        }
        /* Check if button S4 is pressed. */
        currentButtonState = ((P1IN & 0x20) >> 5);
        if(currentButtonState == 0){
            button = 4098;
            /* Button S4 decrements. */
            xQueueSendToBack(xQueueT2, &button, portMAX_DELAY);
            continue;
        }
    }
}

/*
 * @brief main function
 */
void main( void )
{
    /* Configure peripherals */
    prvSetupHardware();

    /* Create tasks */
    xTaskCreate( xTask1,
                 "Task 1",
                 configMINIMAL_STACK_SIZE,
                 NULL,
                 TASK_1_PRIO,
                 &xTask1Handle
               );
    xTaskCreate( xTask3,
                 "Task 3",
                 configMINIMAL_STACK_SIZE,
                 NULL,
                 TASK_3_PRIO,
                 &xTask3Handle
               );
    xTaskCreate( xTask2,
                 "Task 2",
                 configMINIMAL_STACK_SIZE,
                 NULL,
                 TASK_2_PRIO,
                 &xTask2Handle
               );
    /* Create timer */
    xADCTimer         = xTimerCreate("ADC timer",
                                       pdMS_TO_TICKS(mainADC_CONVERSION_PERIOD),
                                       pdTRUE,
                                       NULL,
                                       xADCTimerCallback);
    /* Start timer with initial period */
    xTimerStart(xADCTimer,portMAX_DELAY);
    /* Create FreeRTOS objects  */
    xADCQueue           = xQueueCreate(SEND_TO_QUEUE_FROM_ISR_LENGTH, sizeof(ADCMessage));
    xSendMailbox0       = xQueueCreate(MAILBOX_LENGTH, sizeof(uint16_t));
    xSendMailbox1       = xQueueCreate(MAILBOX_LENGTH, sizeof(uint16_t));
    xQueueT2            = xQueueCreate(QUEUE_T2_LENGTH, sizeof(uint16_t));
    /* Start the scheduler. */
    vTaskStartScheduler();

    /* If all is well then this line will never be reached.  If it is reached
    then it is likely that there was insufficient (FreeRTOS) heap memory space
    to create the idle task.  This may have been trapped by the malloc() failed
    hook function, if one is configured. */
    for( ;; );
}

/*
 * @brief Configure hardware upon boot
 */
static void prvSetupHardware( void )
{
    taskDISABLE_INTERRUPTS();

    /* Disable the watchdog. */
    WDTCTL = WDTPW + WDTHOLD;

    hal430SetSystemClock( configCPU_CLOCK_HZ, configLFXT_CLOCK_HZ );
    /* Initialize buttons. */
    /* Set direction to input. */
    P1DIR &= ~0x30;
    /* Enable pull-up resistor. */
    P1REN |= 0x30;
    P1OUT |= 0x30;
    /* Enable interrupts for pins connected to S1 and S2.*/
    P1IE  |= 0x30;
    P1IFG &=~0x30;
    /* Interrupt is generated during high to low transition. */
    P1IES |= 0x30;

    /* Initialize UART. */
    P4SEL       |= BIT4+BIT5;                    // P4.4,5 = USCI_AA TXD/RXD
    UCA1CTL1    |= UCSWRST;                      // **Put state machine in reset**
    UCA1CTL1    |= UCSSEL_2;                     // SMCLK
    UCA1BRW      = 1041;                         // 1MHz - Baudrate 9600
    UCA1MCTL    |= UCBRS_6 + UCBRF_0;            // Modulation UCBRSx=1, UCBRFx=0
    UCA1CTL1    &= ~UCSWRST;                     // **Initialize USCI state machine**
    UCA1IE      |= UCRXIE;                       // Enable USCI_A1 RX interrupt

    /* Initialize ADC. */
    ADC12CTL0   &= ~ADC12ENC;               // ADC12_A disable conversion
    ADC12CTL0   = ADC12SHT02 + ADC12ON;     // Sampling time, ADC12 on
    ADC12CTL2 = ADC12RES_2;
    ADC12CTL0   |= ADC12MSC;                // Further sample-and-conversions are performed automatically
    ADC12CTL1   = ADC12SHP;                 // Use sampling timer
    ADC12CTL1   |= ADC12CONSEQ_1;           // Sequence of channels
    ADC12CTL1   |= ADC12SSEL_0;             // ADC12_A clock source select
    ADC12MCTL0  = ADC12INCH_0;              // Input channel select for MEM0
    ADC12MCTL1  = ADC12INCH_1;              // Input channel select for MEM1
    ADC12MCTL1  |= ADC12EOS;                // End of sequence
    ADC12IE     |= ADC12IE0 | ADC12IE1;     // Interrupt enable for channels 0 and 1
    ADC12CTL0   |= ADC12ENC;                // ADC12_A enable conversion
    P6SEL       |= BIT0 | BIT1;             // P6.0 and P6.1 ADC option select
    /* Initialize LEDs. */
    vHALInitLED();
//    /* Initialize display. */
//    vHAL7SEGInit();
    /* Enable global interrupts. */
    taskENABLE_INTERRUPTS();
}
void __attribute__ ( ( interrupt( ADC12_VECTOR  ) ) ) vADC12ISR( void )
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    ADCMessage poruka1, poruka2;
    switch(__even_in_range(ADC12IV, 34))
    {
        case  0: break;                           // Vector  0:  No interrupt
        case  2: break;                           // Vector  2:  ADC overflow
        case  4: break;                           // Vector  4:  ADC timing overflow
        case  6:                                  // Vector  6:  ADC12IFG0

            poruka1.kanal = 0;
            poruka1.vrijednost = ADC12MEM0;
            xQueueSendToBackFromISR(xADCQueue,&poruka1,&xHigherPriorityTaskWoken);

            break;
        case  8:

            poruka2.kanal = 1;
            poruka2.vrijednost = ADC12MEM1;
            xQueueSendToBackFromISR(xADCQueue,&poruka2,&xHigherPriorityTaskWoken);

            vTaskNotifyGiveFromISR(xTask1Handle, &xHigherPriorityTaskWoken);

            break;
        case 10: break;                           // Vector 10:  ADC12IFG2
        case 12: break;                           // Vector 12:  ADC12IFG3
        case 14: break;                           // Vector 14:  ADC12IFG4
        case 16: break;                           // Vector 16:  ADC12IFG5
        case 18: break;                           // Vector 18:  ADC12IFG6
        case 20: break;                           // Vector 20:  ADC12IFG7
        case 22: break;                           // Vector 22:  ADC12IFG8
        case 24: break;                           // Vector 24:  ADC12IFG9
        case 26: break;                           // Vector 26:  ADC12IFG10
        case 28: break;                           // Vector 28:  ADC12IFG11
        case 30: break;                           // Vector 30:  ADC12IFG12
        case 32: break;                           // Vector 32:  ADC12IFG13
        case 34: break;                           // Vector 34:  ADC12IFG14
        default: break;
    }
    /* trigger scheduler if higher priority task is woken */
    portYIELD_FROM_ISR( xHigherPriorityTaskWoken );
}
void __attribute__ ( ( interrupt( PORT1_VECTOR  ) ) ) vPORT1ISR( void )
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    /* Notify Button task that one of the button is pressed*/
    /* Note: This check is not truly necessary but it is good to
     * have it*/
    if(((P1IFG & 0x10) == 0x10) || ((P1IFG & 0x20) == 0x20)){
        vTaskNotifyGiveFromISR(xTask3Handle, &xHigherPriorityTaskWoken);
    }
    /*Clear IFG register on exit. Read more about it in offical MSP430F5529 documentation*/
    P1IFG &=~0x30;
    /* trigger scheduler if higher priority task is woken */
    portYIELD_FROM_ISR( xHigherPriorityTaskWoken );
}
void __attribute__ ( ( interrupt( USCI_A1_VECTOR  ) ) ) vUARTISR( void )
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    uint16_t    formatted_data;
    switch(UCA1IV)
    {
        case 0:break;                             // Vector 0 - no interrupt
        case 2:                                   // Vector 2 - RXIFG
            data[data_cnt] = UCA1RXBUF; // put new data into buffer
            data_cnt += 1;              // increment counter
            if (data_cnt >= PCKG_SIZE)  // if the buffer is full, start transmit phase
            {
                package_received = 1;
            }
            if(package_received ==1){
                formatted_data = 100*data[0] + data[1];
                formatted_data &= 0xFFF;
                package_received = 0;
                data_cnt = 0;
                xQueueSendToBackFromISR(xQueueT2, &formatted_data, &xHigherPriorityTaskWoken);
            }
        break;
        case 4:break;                             // Vector 4 - TXIFG
        default: break;
    }
    /* trigger scheduler if higher priority task is woken */
    portYIELD_FROM_ISR( xHigherPriorityTaskWoken );
}
