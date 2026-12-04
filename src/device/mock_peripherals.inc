/* Aster | A S T E R | 2026-11-21
 * Deterministic desktop devices. Included inside the mock operation switch.
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#if DEVICE_GPIO_CONFIGURE_ENABLE
case ASTER_GPIO_CONFIGURE:
    if (c->selector >= 32) return ASTER_INVALID;
    d->settings[c->selector] = c->value;
    break;
#endif
#if DEVICE_UART_CONFIGURE_ENABLE
case ASTER_UART_CONFIGURE:
    if (!c->selector) return ASTER_INVALID;
    d->frequency = c->selector; d->mode = c->value;
    break;
#endif
#if DEVICE_UART_READ_ENABLE
case ASTER_UART_READ:
    length = c->result_capacity < d->used ? c->result_capacity : d->used;
    if (length) {
        memcpy(output,d->bytes,length);
        memmove(d->bytes,d->bytes+length,d->used-length);
        d->used -= length;
    }
    result->length = length;
    return ASTER_OK;
#endif
#if DEVICE_UART_DRAIN_ENABLE
case ASTER_UART_DRAIN: break; /* Loopback completes before the write returns. */
#endif
#if DEVICE_UART_FLUSH_ENABLE
case ASTER_UART_FLUSH:
    if (!c->selector || c->selector > 3) return ASTER_INVALID;
    if (c->selector & 1) d->used = 0;
    break;
#endif
#if DEVICE_UART_SET_SIGNALS_ENABLE
case ASTER_UART_SET_SIGNALS:
    d->signals = (d->signals & ~c->selector) | (c->value & c->selector);
    break;
#endif
#if DEVICE_BLE_DISCOVER_SERVICES_ENABLE || DEVICE_BLE_DISCOVER_CHARACTERISTICS_ENABLE
case ASTER_BLE_DISCOVER_SERVICES:
case ASTER_BLE_DISCOVER_CHARACTERISTICS: {
    static const unsigned char service[]={1,0,2,0x0f,0x18};
    static const unsigned char characteristic[]={0x25,0,2,0x19,0x2a};
    if (!h->connected) return ASTER_CLOSED;
    if (c->operation==ASTER_BLE_DISCOVER_CHARACTERISTICS && c->selector!=1) return ASTER_NOT_FOUND;
    data=c->operation==ASTER_BLE_DISCOVER_SERVICES?service:characteristic;length=sizeof(service);break;
}
#endif
#if DEVICE_BLE_SET_NOTIFY_ENABLE
case ASTER_BLE_SET_NOTIFY:
    if (!h->connected || c->selector!=0x25 || c->value>1) return ASTER_INVALID;
    h->mute_notifications=!c->value;break;
#endif
#if DEVICE_BLE_PAIR_ENABLE
case ASTER_BLE_PAIR:
    if (!h->connected) return ASTER_CLOSED;
    h->paired=true;break;
#endif
#if DEVICE_WLAN_SCAN_ENABLE
case ASTER_WLAN_SCAN:
    st=emit(h,ASTER_WLAN_NETWORK,1,"AsterLab",8);value=1;break;
#endif
#if DEVICE_WLAN_SET_CREDENTIALS_ENABLE
case ASTER_WLAN_SET_CREDENTIALS:
    if (c->length>64) return ASTER_LIMIT;
    break; /* The simulator never stores a secret. */
#endif
#if DEVICE_WLAN_START_AP_ENABLE
case ASTER_WLAN_START_AP:
    if (!c->length || c->length>32 || c->selector<1 || c->selector>14) return ASTER_INVALID;
    return wlan_snapshot(d,"ap",c->data,c->length);
#endif
#if DEVICE_WLAN_STOP_AP_ENABLE
case ASTER_WLAN_STOP_AP: return wlan_state(d,false);
#endif
#if DEVICE_I2C_CONFIGURE_ENABLE || DEVICE_SPI_CONFIGURE_ENABLE || DEVICE_CAN_CONFIGURE_ENABLE
case ASTER_I2C_CONFIGURE: case ASTER_SPI_CONFIGURE: case ASTER_CAN_CONFIGURE:
    if (!c->selector) return ASTER_INVALID;
    d->frequency=c->selector;d->mode=c->value;break;
#endif
#if DEVICE_I2C_SCAN_ENABLE
case ASTER_I2C_SCAN: {
    static const uint8_t address[]={0x50,0};
    data=address;length=sizeof(address);break;
}
#endif
#if DEVICE_I2C_READ_ENABLE || DEVICE_I2C_WRITE_ENABLE || DEVICE_I2C_TRANSFER_ENABLE
case ASTER_I2C_READ: case ASTER_I2C_WRITE: case ASTER_I2C_TRANSFER: {
    if (c->selector!=0x50) return ASTER_NOT_FOUND;
    if (c->result_capacity>sizeof(d->bytes) || c->length>sizeof(d->bytes)) return ASTER_LIMIT;
    const uint8_t *tx=c->data;
    if (c->length) {
        d->cursor=tx[0];
        for (size_t i=1;i<c->length;++i) d->bytes[d->cursor++]=tx[i];
    }
    for (size_t i=0;i<c->result_capacity;++i) ((uint8_t *)output)[i]=d->bytes[d->cursor++];
    result->value=(uint32_t)c->length;result->length=c->result_capacity;return ASTER_OK;
}
#endif
#if DEVICE_I2C_RECOVER_ENABLE
case ASTER_I2C_RECOVER: d->cursor=0;break;
#endif
#if DEVICE_SPI_TRANSFER_ENABLE
case ASTER_SPI_TRANSFER:
    data=c->data;length=c->length;break;
#endif
#if DEVICE_SPI_WRITE_ENABLE
case ASTER_SPI_WRITE:
    if (c->length>sizeof(d->bytes)) return ASTER_LIMIT;
    if (c->length) memcpy(d->bytes,c->data,c->length);
    d->used=c->length;value=(uint32_t)c->length;break;
#endif
#if DEVICE_SPI_READ_ENABLE
case ASTER_SPI_READ:
    if (c->result_capacity>d->used) return ASTER_IO;
    data=d->bytes;length=c->result_capacity;break;
#endif
#if DEVICE_PWM_CONFIGURE_ENABLE || DEVICE_PWM_SET_FREQUENCY_ENABLE || DEVICE_SENSOR_CONFIGURE_ENABLE || DEVICE_ADC_CONFIGURE_ENABLE || DEVICE_DAC_CONFIGURE_ENABLE || DEVICE_PWM_SET_DUTY_ENABLE || DEVICE_DAC_WRITE_ENABLE || DEVICE_POWER_SET_OUTPUT_ENABLE
case ASTER_PWM_CONFIGURE: case ASTER_PWM_SET_FREQUENCY: case ASTER_SENSOR_CONFIGURE:
case ASTER_ADC_CONFIGURE: case ASTER_DAC_CONFIGURE: case ASTER_PWM_SET_DUTY:
case ASTER_DAC_WRITE: case ASTER_POWER_SET_OUTPUT:
    if (c->selector>=32) return ASTER_INVALID;
    if(c->operation==ASTER_PWM_CONFIGURE || c->operation==ASTER_PWM_SET_FREQUENCY) {
        if(!c->value)return ASTER_INVALID;
        d->frequencies[c->selector]=c->value;
    } else d->settings[c->selector]=c->value;
    break;
#endif
#if DEVICE_PWM_START_ENABLE || DEVICE_PWM_STOP_ENABLE || DEVICE_ADC_STOP_SAMPLING_ENABLE || DEVICE_SENSOR_STOP_SAMPLING_ENABLE
case ASTER_PWM_START: case ASTER_PWM_STOP: case ASTER_ADC_STOP_SAMPLING:
case ASTER_SENSOR_STOP_SAMPLING:
    if(c->selector>=32)return ASTER_INVALID;
    if(c->operation==ASTER_PWM_START)d->pins|=1u<<c->selector;
    else d->pins&=~(1u<<c->selector);
    break;
#endif
#if DEVICE_ADC_START_SAMPLING_ENABLE || DEVICE_SENSOR_START_SAMPLING_ENABLE
case ASTER_ADC_START_SAMPLING: case ASTER_SENSOR_START_SAMPLING:
    if(c->selector>=32 || !c->value)return ASTER_INVALID;
    d->pins|=1u<<c->selector;
    {
        uint8_t adc_sample[2]={(uint8_t)(100+c->selector),0};
        bool adc=c->operation==ASTER_ADC_START_SAMPLING;
        st=emit(h,adc?ASTER_ADC_SAMPLE:ASTER_SENSOR_SAMPLE,c->selector,adc?adc_sample:d->bytes,2);
    }
    break;
#endif
#if DEVICE_ADC_READ_ENABLE
case ASTER_ADC_READ:
    if(c->selector>=32)return ASTER_INVALID;
    value=100+c->selector;break;
#endif
#if DEVICE_SENSOR_READ_ENABLE
case ASTER_SENSOR_READ:
    if(c->selector>=32)return ASTER_INVALID;
    data=d->bytes;length=2;break;
#endif
#if DEVICE_SENSOR_CALIBRATE_ENABLE
case ASTER_SENSOR_CALIBRATE:
    if(c->selector>=32)return ASTER_INVALID;
    d->bytes[0]=0;break;
#endif
#if DEVICE_CAN_START_ENABLE || DEVICE_CAN_RECOVER_ENABLE
case ASTER_CAN_START: case ASTER_CAN_RECOVER: d->running=true;break;
#endif
#if DEVICE_CAN_STOP_ENABLE
case ASTER_CAN_STOP: d->running=false;break;
#endif
#if DEVICE_CAN_WRITE_ENABLE
case ASTER_CAN_WRITE:
    if(!d->running)return ASTER_CLOSED;
#if DEVICE_CAN_READ_ENABLE
    if(d->used)return ASTER_BUSY;
#endif
    for(unsigned i=0;i<4;++i)d->bytes[i]=(uint8_t)(c->selector>>(8*i));
    d->bytes[4]=(uint8_t)c->value;d->bytes[5]=(uint8_t)c->length;
    if(c->length)memcpy(d->bytes+6,c->data,c->length);
    d->used=6+c->length;st=emit(h,ASTER_CAN_FRAME,c->selector,d->bytes,d->used);break;
#endif
#if DEVICE_CAN_READ_ENABLE
case ASTER_CAN_READ:
    if(!d->running)return ASTER_CLOSED;
    if(!d->used)return ASTER_BUSY;
    if(d->used>c->result_capacity)return ASTER_LIMIT;
    data=d->bytes;length=d->used;d->used=0;break;
#endif
#if DEVICE_BLOCK_READ_BLOCKS_ENABLE || DEVICE_BLOCK_WRITE_BLOCKS_ENABLE || DEVICE_BLOCK_ERASE_ENABLE
case ASTER_BLOCK_READ_BLOCKS: case ASTER_BLOCK_WRITE_BLOCKS: case ASTER_BLOCK_ERASE: {
    const size_t block=16;
    if(c->selector>=sizeof(d->bytes)/block) return ASTER_INVALID;
    size_t offset=c->selector*block, available=sizeof(d->bytes)-offset;
    if(c->operation==ASTER_BLOCK_ERASE) {
        if(c->value>available/block)return ASTER_LIMIT;
        memset(d->bytes+offset,0,c->value*block);
    } else if(c->operation==ASTER_BLOCK_READ_BLOCKS) {
        length=c->result_capacity;
        if(length%block || length>available)return ASTER_INVALID;
        data=d->bytes+offset;
    } else {
        if(c->length%block || c->length>available)return ASTER_INVALID;
        if(c->length)memcpy(d->bytes+offset,c->data,c->length);
        value=(uint32_t)c->length;
    }
    break;
}
#endif
#if DEVICE_KV_SET_ENABLE || DEVICE_KV_GET_ENABLE || DEVICE_KV_REMOVE_ENABLE
case ASTER_KV_SET: case ASTER_KV_GET: case ASTER_KV_REMOVE: {
    /* Packed records: key length, value length, key, value. No per-key allocation. */
    size_t key=c->operation==ASTER_KV_SET ? c->selector : c->length;
    size_t offset=0,old=0;
    while(offset<d->used) {
        size_t size=2u+d->bytes[offset]+d->bytes[offset+1];
        if(d->bytes[offset]==key && !memcmp(d->bytes+offset+2,c->data,key)) {old=size;break;}
        offset+=size;
    }
    if(c->operation!=ASTER_KV_SET && !old)return ASTER_NOT_FOUND;
    if(c->operation==ASTER_KV_GET) {
        data=d->bytes+offset+2+key;length=old-2-key;
        break;
    }
    size_t replacement=0;
    if(c->operation==ASTER_KV_SET) {
        if(c->length>sizeof(d->bytes)-2 || c->length+2>sizeof(d->bytes)-(d->used-old))return ASTER_LIMIT;
        replacement=c->length+2;
    }
    memmove(d->bytes+offset+replacement,d->bytes+offset+old,d->used-offset-old);
    d->used=d->used-old+replacement;
    if(replacement) {
        d->bytes[offset]=(uint8_t)key;d->bytes[offset+1]=(uint8_t)(c->length-key);
        memcpy(d->bytes+offset+2,c->data,c->length);
    }
    break;
}
#endif
#if DEVICE_KV_COMMIT_ENABLE || DEVICE_BLOCK_SYNC_ENABLE
case ASTER_KV_COMMIT: case ASTER_BLOCK_SYNC: break;
#endif
#if DEVICE_POWER_READ_ENABLE
case ASTER_POWER_READ:
    if(c->selector>=32)return ASTER_INVALID;
    value=d->settings[c->selector];break;
#endif
#if DEVICE_POWER_SET_CHARGE_MODE_ENABLE
case ASTER_POWER_SET_CHARGE_MODE: d->mode=c->selector;break;
#endif
#if DEVICE_POWER_SLEEP_ENABLE
case ASTER_POWER_SLEEP: d->sleep_ms=c->selector;break;

#endif
